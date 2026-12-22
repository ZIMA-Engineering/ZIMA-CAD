# CFD studies on model geometry

Double-click **CFD** in the Part or Assembly tree. The regular commands are **Create 2D study** and **Create 3D study**. A new 2D study uses a document Sketch or a straight section through a calculated material Body in a Part. Select a Sketch in the Tree to preselect it. With no explicit selection the dialog prefers an available section. The 2D calculation and pressure transfer continue to use their own window. Equation examples are available to previously saved example studies. Use the Sections group to create a section.

## External air in the model View

Select a calculated solid Body, or one Body of one placed Part in an Assembly. A representative skeleton must contain material. The source key includes the instance path and Body ID. Repeated occurrences remain distinct. The calculation uses the published geometry at that occurrence. Regenerate stale dependencies explicitly.

Select the Body in the View or Tree using the reference field. Its eye inspects the wire. The placement controls, work plane, offset, Sketch and air settings share one page. Flow follows the selected plane normal. Automatic XY uses local +Z, XZ uses +Y, and YZ uses +X. Reverse changes only the flow direction. Pressure moments are about the study frame origin. The model and study origins use the View's visibility settings. Opening Properties, solving and publishing the result retain the user's view.

Without a position or Sketch the inlet is placed upstream of the selected Body using the clearance. A positional reference or numeric translation places the source at the resolved coordinates. A plane offset acts along its own normal, independently of flow reversal. The inlet must lie upstream of the material. The outlet follows the downstream extent plus clearance. The transient outline uses display bounds for speed. Entering Sketch and calculating the domain use optimal bounds of the calculated BRep.

**Sketch** starts with a rectangle on the inlet plane. Edit it or draw one closed rectangle in the local frame. The study keeps the optional local Sketch in its settings and leaves the Body history untouched. The rectangular prism can intersect the material at its lateral slip walls. The calculation checks the exact intersection volume independently against the subtracted fluid and integrates loads on exposed material only. This describes a confined section with no flow through the side boundaries. It does not account for the remainder of the wing or its tip effects. Choose reference area and length for the actual section under study.

Set the air state, speed, inner and outer mesh sizes. **Solve 3D flow** computes the potential field. Choose surface pressure, streamline speed or a section display and confirm with **OK**. The pressure view supports a monochrome streamline overlay. The speed view colors the paths themselves. Seeds per side sets the number of inlet samples in each direction without remeshing. Pressure is relative to free stream. A streamline follows the constant velocity in its tetrahedron to the next face and continues through its recorded neighbor. A wall, zero velocity or the tracing limit ends the path.

Pressure-only force uses the oriented boundary area vectors of the air mesh. The displayed moment is the sum of the cross products of the triangle centroid offsets with their pressure forces. The vectors use model XYZ axes. Reference area and length enable normalization by dynamic pressure times area and by that quantity times length. Mesh asymmetry and domain boundaries can produce residual pressure forces even on symmetric bodies. Check flux balance, residuals and sensitivity to mesh and box size. This low-speed steady inviscid model has no circulation or viscous drag model. It does not predict lift, total drag, separation, turbulence or stall.

The existing study settings store the placement and display inputs. Accepting a study inserts or edits one CFD Tree item. Cancel leaves it untouched. Mesh and field results are session data. Recompute after reopening a file. Legacy finite-wing and sketched tunnel studies retain their original editors. Their corresponding sections below document these legacy workflows.

The three Parts in the CFD example folder all have 8 m² planform area. The 8 m rectangular example includes a section. The 8 m elliptical and 4 m delta examples are embedded imported solids. The closed NACA 0012 half-profile uses x/c = t². Elliptical sections scale with the cosine of the span angle. Delta sections taper linearly to tips on the straight trailing edge. The analysis does not assume any of those planforms.

#### External air verification on Windows

The December 22 GUI run used three separate copies of the example Parts.
With a Body active, use a plane from its Origin for a placement reference.
The test selected the Body in the Tree and View, inspected the wire, cancelled
Sketch, picked the Body YZ plane and changed its distance to −2150 mm.
It checked the inlet vertices against the resolved plane, selected a whole
Origin and changed the local plane offset twice. It compared camera pose and
screen rays through opening, editing, solving, publishing and reopening.
The test checked that another Part did not inherit the previous study origin.

On the straight wing it dragged one corner of the prepared rectangle in
Sketcher, returned with OK and discarded the study draft. A separate exact
1800 mm wide rectangle exercised the solve and native save and reload.
All mesh nodes were within the specified span. The three solves below used
20 m/s. Times include processing the Solve click in this run.

| Geometry | Tetrahedra | Solve (s) |
| --- | ---: | ---: |
| Straight, 1800 mm span inside the domain | 16,342 | 1.13 |
| Elliptical, full span | 103,697 | 3.48 |
| Delta, full span | 272,794 | 15.90 |

This check exercises the existing rectangle tool as a private study input.
It does not cover every Sketch dimension, lock state, drag direction or
Undo/Redo sequence inside this editor. The three cases use Parts. The
Assembly test below exercises occurrence selection in the legacy tunnel.

## External air verification on Windows, 2026-12-22

The native volume tests check uniform flow at three seed densities, a pressure resultant and its moment after shifting the reference. The external air UI test uses temporary copies of the three distributed Parts, checks that the default frame points along X, verifies the full Origin and Cancel, and checks reuse of the solution when switching display modes. It checks each of 49 paths per case against the four half-spaces of each traversed tetrahedron, then confirms and reopens the study, edits the air source, saves and reloads the Part and checks all five placement references. One Windows release-mode run at 20 m/s gave the following results. Timings include the solve action and path checks, exclude loading the Part and are not performance guarantees.

| Planform | Tetrahedra | Elapsed | Reported residual |
| --- | ---: | ---: | ---: |
| Rectangular | 76,401 | 5.49 s | 9.86 × 10⁻⁸ |
| Elliptical | 103,697 | 4.03 s | 9.26 × 10⁻⁸ |
| Delta | 272,794 | 17.93 s | 9.83 × 10⁻⁸ |

The airfoil GUI regression checks an empty document, model section and Sketch, all seven UI languages, pressure transfer, an invalid open profile and two occurrences of the same Part in an Assembly. Changing the occurrence invalidates the domain and field. These tests check equations and the user workflow. They do not establish mesh independence or validate results against wind tunnel measurements. This change was tested on Windows only.

## Source and calculation

Use one closed contour without holes. Place the nose on the left and the sharp trailing edge on the right, with the chord along local +X. Each side must be single valued in X. The adapter uses the native extrusion boundaries for Sketches and an OCCT plane intersection on the calculated shape for sections. It follows shared vertices, evaluates the curves in the section frame and brackets the intersections at cosine-spaced chord stations. The screen mesh and camera never define the profile. A folded, blunt or multi-element profile is outside this model. Sampling the parameter intervals to bracket intersections does not certify arbitrary spline topology.

The example uses a 1,000 mm chord and the [closed trailing edge variant of the four-digit NACA polynomial](https://moodle2.units.it/pluginfile.php/304597/mod_resource/content/1/Esercitazione_xfoil_minDRAG.pdf#page=3). Setting x/c = t² produces both halves with t from −1 to 1.

On a complete, closed, non-periodic B-spline generator of a straight
extrusion, a transverse cut can be computed without refitting the profile.
First verify a single closed intersection edge with its vertex at the
projected seam. Project the original poles onto the section plane along
the extrusion direction, retaining the weights and knots. Other cases
continue to use the OCCT intersection curves. On a 2% parabolic camber
example the previous fitted cut shifted root lift at zero incidence from
58.5432 to 58.5031 N/m. The projected cut differs from the original by
less than 0.00004 N/m in a Windows check using 0.5 m and 8 m extrusions
as profile sources for the same 8 m analysis.

The steady, incompressible potential-flow solver uses a [linear vortex panel method](https://www.engapplets.vt.edu/fluids/vpm/vpminfo.html). The unknowns are the nodal sheet strengths. Midpoint no-penetration equations and the trailing-edge Kutta condition close the system. Two unit free streams share a factorization so angle changes can reuse the geometry. Speed changes scale the dimensional velocities and pressures. The panel count is 96 per side. The UI limits incidence to ±15° and rejects cases with a computed surface speed above 100 m/s or Mach 0.3. These limits do not establish physical validity. Separation, stall, skin friction, reliable drag and finite-wing effects are outside the calculation. Playback illustrates steady streamlines.

## Surface loads

Gauge pressure is Δp = ½ρU²(1 − (Vt/U)²), with the selected dry-air density (1.225 kg/m³ by default). The CSV runs counterclockwise from the upper trailing edge to the nose and back along the lower surface. Coordinates are in millimetres relative to the leading edge. Positive pressure acts inward and negative pressure represents suction. For a panel increment (dx, dy) **in metres**, its force per metre of span is Δp(−dy, dx). Mz per metre is x·Fy − y·Fx at the panel midpoint in metres, positive counterclockwise. Pressure is exported in Pa and MPa.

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

## Legacy finite-wing study

Open **CFD → Create 3D study**. Select the built-in profile, a Sketch
or a Body section using the same profile rules as in 2D. Enter the full
span explicitly in millimetres. This defines an idealized wing about the
quarter-chord line. The selected section supplies the root chord and
normalized profile. The study does not infer a planform or a span from a
solid. Rotating or zooming changes only the view. Double-click resets it.
Drag the chart cursor from the centre to the tip to inspect both symmetric
stations. The CSV uses signed span coordinates from left tip to right tip
and the chart uses the absolute distance from the centre.

The spanwise calculation is available in
`zima/flow/finite_wing.hpp`. It is independent of the uniform 2D pressure
transfer above. It models a symmetric
unswept, untwisted rectangular or elliptic planform, using a single section
and the full tip-to-tip span. This is a linear lifting-line approximation
for attached flow on wings of moderate to high aspect ratio. It does not
resolve a 3D fluid volume, profile drag, stall or propellers.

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

### Surface estimates

For each of 129 span stations, subtract the induced angle from the input
incidence and evaluate the section panels at this effective angle. The
dimensional velocity scale remains the free-stream speed. The display
interpolates between adjacent stations. End caps have no pressure or
temperature data. The elliptic tip is interpreted as the zero-chord limit.
These independent strip estimates neglect spanwise velocity and tip flow.
The lifting-line coefficients determine the force totals. Do not integrate
the approximate panel map as an equivalent 3D pressure load. The existing
FEM pressure transfer still uses its separate uniform 2D assumption.

Changing only air state or speed rescales the stored velocities. Changing
the profile replaces the panel solution. Changing incidence, planform or
span also invalidates the lifting line and section samples. The CSV contains
257 cosine-spaced rows with local chord, lift per span, induced angle,
free-stream conditions, Reynolds number based on local chord and wing
coefficients. The last two columns repeat the full wing totals in N.

## Air state and thermal interpretation

Both studies start at standard sea level. Select a geopotential height
from 0 to 20,000 m, or supply measured static air temperature in °C and
absolute pressure in kPa. The [1976 standard atmosphere](https://www.pdas.com/atmosdef.html)
uses a temperature lapse of 6.5 K/km to 11 km and an isothermal layer
above that. Use the unrounded state in the calculation. The manual mode
uses the two explicit inputs independently of height. The temporary FEM
load retains the air inputs when reopened on the same mesh.

For dry air, use R = 101325 / (1.225 × 288.15) J/(kg K), γ = 1.4 and
cp = 3.5R. Density is p/(RT), sound speed is √(γRT) and dynamic pressure
is ρU²/2. Sutherland viscosity in Pa s is 1.458 × 10⁻⁶ T^(3/2)/(T+110.4)
for T in K. The displayed Reynolds number is based on the root chord.
It is diagnostic only. This potential-flow calculation has no viscous
correction. The low-speed guard checks panel speeds in addition to the
free stream. See the [atmosphere tables](https://www.pdas.com/bigtables.html)
and the [NASA stagnation relations](https://www.grc.nasa.gov/www/k-12/airplane/isentrop.html).

For an adiabatic outer flow use T₀ = T∞ + U²/(2cp) and T = T₀ − V²/(2cp)
with local outer speed V. At 20 m/s the stagnation rise is about 0.199 K.
The temperature plot estimates the static temperature outside the boundary
layer. Wall temperature depends on recovery, heat transfer and conduction.
[NASA measurements on the NACA 0012](https://ntrs.nasa.gov/citations/19900009887)
illustrate the effects of surface condition and operating point. For
future thermal coupling, a local convective boundary law would need a
validated transfer coefficient and recovery temperature. A thermal solve
would then provide the material temperature field for structural FEM.

If a selected Part has both thermal expansion properties, enter an
independent uniform material temperature to see Δb = bα(Tmaterial − Tref).
This is a free expansion estimate with constant α. It imposes no mechanical
restraints and calculates neither thermal stress nor strength at temperature.
No air temperature is imposed on the solid. Study inputs, plots and estimates
are transient. Native document formats are unchanged.

## Windows verification of the study command

The GUI fixture opens both 8 m Parts and compares Sketch and Body section
results. It checks all seven interface languages, the view drag and reset,
the chart cursor, incidence reversal, manual air, the Mach guard, free
expansion, CSV totals, cancellation and middle-button confirmation. It
also checks that air inputs survive reopening a temporary pressure load
on the active FEM mesh. The Czech run measured 81 ms to open the 3D
dialog and select the Sketch, and 13 ms for one drag update. These local
measurements include event processing and are not performance guarantees.

| Rectangular wing at 20 m/s and sea level | Incidence | CL | CDi | Lift, N | Induced drag, N |
|---|---:|---:|---:|---:|---:|
| NACA 0012 | +5° | 0.455408 | 0.00875229 | 892.600 | 17.1545 |
| Same thickness with 2% parabolic camber | 0° | 0.211134 | 0.00188113 | 413.823 | 3.6870 |

Both use a 1 m chord. The second profile adds 0.08 u(1 − u) to each
normalized ordinate, where u = x/c. Independent trapezoidal integration
of each CSV reproduced lift and induced drag to within 0.003%. STEP
round trips through the local CLI returned one calculated solid per file.
No independent volume CFD, wind-tunnel, Linux or macOS validation was run.

## Legacy wind tunnel geometry

Open a calculated Part or Assembly and use **CFD → Wind tunnel**.
The [8 m NACA 0012 example](../../www/0300-documentation/work-examples/10-CFD/NACA-0012-8m.prtz)
is available in **Work examples → CFD**. Its Wing is a symmetric Feature
with a 1 m chord and 4 m on each side. The Part includes section A–A and
two independent inlet Sketches. Choose either inlet with a length of
7,000 mm. The inlet normal sets the positive flow direction. Reverse it
to extrude upstream from the same Sketch. The exact rectangular prism or
cylinder must contain the selected Body with positive clearance.
For a 2D study select the Wing section. A Sketch intersection at the
symmetric join can be obtained from either adjacent side face. Insert
the contour once to avoid overlapping boundaries.

Select one resulting solid Body. In an Assembly the selected occurrence
uses its published placement. Regenerate explicitly to update the Assembly
after a source edit. Other occurrences remain outside this study.

For automatic bounds the two angles specify the incoming air velocity in document coordinates.
For XY angle a and elevation b the downstream unit vector is
(cos a cos b, sin a cos b, sin b). Local up is (−sin a, cos a, 0)
and the remaining axis is their cross product. Reversal flips the flow
and lateral axes. Upstream and downstream clearances follow the flow.
Side and vertical clearances apply to each of the two opposite walls.

The model View shows the tunnel outline, inlet arrows and outlet around
the selected solid. Drag with the middle button to orbit and scroll to zoom.
Cancel restores the previous camera and transient geometry.
**OK** prepares one air solid for this open document. **Export air volume**
also prepares it if necessary and writes the result in world coordinates
to STEP in millimetres. Cancel discards the dialog draft. Reopen to inspect
the accepted volume. Settings and shape are transient. CAD history,
Undo/Redo and the native file layout remain independent of the study.

Calculation uses a private copy of the exact placed B-Rep. Compute bounds
in tunnel coordinates without triangulation, include modelling tolerances,
apply clearances, then subtract the Body. Require one valid connected air
solid and verify the material plus air volume against the enclosing prism or cylinder. Span-aware
Gauss–Kronrod integration resolves the curved leading edge. A solid with
trapped air pockets is rejected. Camera, air speed, temperature and altitude
changes do not require a new Boolean operation.

The arrows specify inlet direction. The displayed thermodynamic quantities
describe the freestream. The exported STEP carries geometry only.
Clearances are editable example values. Establish boundary
distance and grid independence separately before interpreting a CFD run.

### Geometry checks on Windows

- The symmetric 8 m wing has a 1 m chord. Set the XY direction to +5°,
  elevation to 0°, upstream to 2 m, downstream to 4 m, and both side
  and vertical clearances to 1 m. The resulting box is approximately
  6996.25 × 10000.00 × 2137.92 mm in length, width and height.
  Air volume is 148.92056 m³. Integrating the closed trailing edge
  NACA 0012 thickness polynomial gives 0.653648 m³ of material.
- The 2% cambered wing uses a 0° XY angle and +12° elevation with 1.3 m
  side clearance and 1.15 m vertical clearance. Check the lateral extent
  against the projected span plus projected chord and both clearances.
  Both STEP exports imported through the CLI as one calculated Body with
  no warnings.
- The native test checks the rotated frame, unit scaling, source placement,
  conservative clearances, independent display geometry, closed cavities,
  invalid inputs and the world-space centre of mass after a STEP round trip.
- The GUI test exercises reversal, accepted settings, cancellation, geometry
  reuse, middle-button confirmation, rotation, both themes and all seven
  application languages. The two-instance Assembly fixture checks that
  preselecting the second occurrence in the Tree gives Z limits of 4500
  and 14500 mm for a 9500 mm translation. Changing occurrences invalidates
  the draft. A Sketch-only Assembly cannot produce an air volume.
- In the Windows GUI run, opening the Czech dialog took 43 ms, reverse
  flow confirmation took 42 ms and preparation plus STEP export took
  83 ms. These are local observations. Linux and macOS verification is
  pending.

## Volume flow in the model View

The Gmsh-enabled build offers **Solve 3D flow** in **CFD → Wind tunnel**.
Set target edge lengths in millimetres near the selected Body and in the
outer region. The interior cut follows the local streamwise and up axes.
Position is a percentage of the full tunnel width, from local −Z to +Z.
Use **OK** to show the selected result on the normal model viewer. Reopen
the tunnel to change the section or switch to surface pressure. **Geometry
only** shows the tunnel outline and clears the result field. Leaving
CFD restores the ordinary scene. The result belongs to
the open document session. Export the entire air mesh and fields to VTU
before closing the document. VTU point coordinates are world millimetres.
Cell arrays contain velocity and speed in m/s, relative pressure in Pa and
dimensionless Cp.

The input is one connected volume of air around the selected exact solid.
Gmsh uses the existing FEM meshing session on an independent topology copy.
Size increases as 0.38 times the distance outside the oriented bounding
box plus the near size, capped at the outer size. Linear tetrahedra
approximate curved walls. Check the displaced volume against the CAD
volume. A discrepancy above 8% blocks display. This gross error check
does not certify local resolution. A sizing budget limits the requested
work and the solver rejects grids above 700,000 cells.

### Discrete model

For unit inlet velocity e, solve for a perturbation potential φ. In each
tetrahedron the velocity is e + ∇φ. Crouzeix–Raviart linear elements use
one unknown per triangular face. For opposite face i, basis function
1 − 3λᵢ has gradient Aᵢ/V, where Aᵢ is the outward area vector. Assemble
Aᵢ·Aⱼ/V. The inlet imposes unit normal inflow, walls and Body impose zero
normal velocity, and the outlet fixes the mean perturbation potential to
zero. Interior faces balance normal flux. Tangential components can jump.
The symmetric Gauss–Seidel preconditioned conjugate gradient solve targets
a relative residual of 10⁻⁷ and checks the recomputed residual and integrated
inlet/outlet balance. A failed or interrupted solve publishes no new field.

Scale the unit solution by inlet speed U. With freestream density ρ and
local speed v, Δp = ρ(U² − v²)/2. This is relative to the nominal
freestream Bernoulli reference. The slice intersects each tetrahedron and
uses its constant value. A quadrilateral intersection is displayed as
two triangles. Surface pressure uses the cell immediately adjacent to
each Body triangle. These are transient results without CAD references.
Camera, slice, speed and air state changes reuse the calculated field.
Changes to the solid, direction, clearance or mesh sizes invalidate it.

The default model is steady, incompressible, inviscid and irrotational
with zero circulation. It gives no lift estimate. Both modes omit a
viscous boundary layer, turbulence, separation, compressibility corrections
and heat transfer. Sharp edges can produce mesh-dependent pressure peaks.
The separate 2D pressure transfer to FEM retains its existing assumptions.

### Optional circulation and prescribed wake

Enable **Wing circulation and wake** for a straight constant-section wing
with its chord along +X, span along Z, aspect ratio at least two and
in-plane flow within 15 degrees of +X. The section comes from the exact
midspan intersection of one solid. The 2D panel and lifting-line solution
prescribes the circulation averaged over each of 48 strips. Quarter-chord
bound segments connect to the trailing edge and continue downstream as
straight wake legs. See the [MIT finite wing lecture](https://ocw.mit.edu/courses/16-100-aerodynamics-fall-2005/a305e52b95b387b2cbd98e633faa5a29_16100lectre32_cj.pdf)
for the horseshoe vortex formulation. A potential correction enforces the
volume mesh flux conditions. The wake does not roll up or iterate with the
wall correction. Rescaling the speed reuses the unit-speed field.

The dialog reports circulation lift and the independently summed surface
pressure forces. The prescribed circulation model cannot predict stall
or profile drag. The two lift estimates differ substantially. Treat these
results as exploratory and keep them separate from design loads.

The Windows native test on the distributed example used 20 m/s,
1.225 kg/m³, +5 degrees and target sizes of 55 and 480 mm. The two
inlets share the same prescribed CL of 0.45541 and lift of 892.60 N.

| Inlet | Integrated pressure lift | Difference from circulation | Solve including mesh |
| --- | ---: | ---: | ---: |
| 2,400 × 10,000 mm rectangle | 746.59 N | −16.4% | 6.43 s |
| 10,000 mm diameter circle | 738.60 N | −17.3% | 7.46 s |

The native checks used the bundled sample as input to zima_tunnel_flow_tests
with arguments 55 5 --inlet 1 and 55 5 --inlet 2. A separate --contour
run checked an individual closed contour at Z = 0 and ±50 mm. The GUI
test exercised face selection, Undo/Redo and reopening a saved intersection.
These checks do not establish mesh independence or experimental accuracy.

### Volume flow checks on Windows

The empty unit cube (six tetrahedra) retains uniform velocity and zero
relative pressure. Tests integrate a transverse section and a diagonal
section on shared faces and reject a duplicate cell. For a sphere of
100 mm radius in a 1.5 m cube, compare the computed velocity at cell
centres within three radii with the unbounded
[analytic sphere solution](https://jupiter.astr.tohoku.ac.jp/~hidekazu/lecture/astrophys_fluid_dyn_en.pdf#page=10).
The unweighted RMS vector difference is 0.04588 times inlet speed for
12,534 cells. This includes finite-wall effects and discretization error.

The straight 8 m NACA 0012 wing used the example geometry settings above
at 20 m/s. The outer target was 480 mm. These individual measurements
include meshing and solving after preparation of the air volume.

| Near size (mm) | Cells | Iterations | Seconds | Displaced volume / CAD volume |
| ---: | ---: | ---: | ---: | ---: |
| 80 | 41,942 | 218 | 2.83 | 0.97322 |
| 55 | 81,572 | 265 | 5.93 | 0.99093 |
| 40 | 150,561 | 319 | 12.01 | 0.99531 |
| 30 | 273,137 | 381 | 28.07 | 0.99730 |

Inlet and outlet both rounded to 427.58364 m³/s at every size. The
2% cambered wing with the same +5° direction and 55 mm target used
81,940 cells, took 5.80 s and gave 427.96378 m³/s at both ends.
These checks establish geometry and flux consistency. They do not
establish pressure convergence or experimental agreement.

An independent meshio and NumPy read of the 55 mm VTU found 17,253
nodes, 81,572 positive tetrahedra and 148.92649 m³ of air. Recomputing
speed from the velocity vectors and pressure from the squared speed
agreed with the exported arrays. Summing signed flux across every shared
face gave a maximum absolute mismatch of 2.20 × 10⁻⁹ m³/s or less.
The largest absolute flux on any individual wall or Body face was below
7.2 × 10⁻¹⁰ m³/s. The inlet and outlet totals were 427.58364341 and
427.58364349 m³/s. These values refer to the unrounded cell vectors.

The Windows UI regression exercises the solved 8 m wing in the real
model View, light and dark themes, all seven translation catalogs, a
moved slice, mesh invalidation, reuse after a speed change, cancellation
during a solve, geometry-only display and return to Modeling. It also
solves a translated occurrence in an Assembly and checks that switching
to another occurrence invalidates the displayed solution in the dialog.
Linux and macOS builds and experimental aerodynamic validation remain
unverified.
