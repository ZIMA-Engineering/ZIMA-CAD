# Planar airfoil study

The CFD workspace is next to FEM in a standalone Part or Assembly. **Create 2D study** opens a temporary analysis. It accepts the built-in NACA 0012 example, an available document Sketch or a straight section through a calculated material Body in a Part. Select a Sketch in the Tree to preselect it. **Save equation** writes the example for the Sketch equation editor. **Export loads** writes a CSV for the current case. Closing the study leaves the model and its history unchanged. There is no new persisted study format.

## Source and calculation

Use one closed contour without holes. Place the nose on the left and the sharp trailing edge on the right, with the chord along local +X. Each side must be single valued in X. The adapter uses the native extrusion boundaries for Sketches and an OCCT plane intersection on the calculated shape for sections. It follows shared vertices, evaluates the curves in the section frame and brackets the intersections at cosine-spaced chord stations. The screen mesh and camera never define the profile. A folded, blunt or multi-element profile is outside this model. Sampling the parameter intervals to bracket intersections does not certify arbitrary spline topology.

The example uses a 1,000 mm chord and the [closed trailing edge variant of the four-digit NACA polynomial](https://moodle2.units.it/pluginfile.php/304597/mod_resource/content/1/Esercitazione_xfoil_minDRAG.pdf#page=3). Setting x/c = t² produces both halves with t from −1 to 1.

The steady, incompressible potential-flow solver uses a [linear vortex panel method](https://www.engapplets.vt.edu/fluids/vpm/vpminfo.html). The unknowns are the nodal sheet strengths. Midpoint no-penetration equations and the trailing-edge Kutta condition close the system. Two unit free streams share a factorization so angle changes can reuse the geometry. Speed changes scale the dimensional velocities and pressures. The panel count is 96 per side. The UI limits incidence to ±15° and rejects cases with a computed surface speed above 100 m/s. These limits do not establish physical validity. Separation, stall, skin friction, reliable drag and finite-wing effects are outside the calculation. Playback illustrates steady streamlines.

## Surface loads

Gauge pressure is Δp = ½ρU²(1 − (Vt/U)²), with ρ = 1.225 kg/m³. The CSV runs counterclockwise from the upper trailing edge to the nose and back along the lower surface. Coordinates are in millimetres relative to the leading edge. Positive pressure acts inward and negative pressure represents suction. For a panel increment (dx, dy) **in metres**, its force per metre of span is Δp(−dy, dx). Mz per metre is x·Fy − y·Fx at the panel midpoint in metres, positive counterclockwise. Pressure is exported in Pa and MPa.

To load a matching linear edge, split the force equally between the two nodes and multiply by the represented span in metres. A different mesh requires conservative transfer and a coordinate transformation. ZIMA-CAD does not assign these rows to FEM nodes automatically. A physical shell load also depends on the internal pressure.

## Windows verification

- `zima_airfoil_tests` checks the native equation, profile orientation, velocity scaling, reflection, invalid inputs, pressure integration and equivalent nodal loads. At 20 m/s and a 1 m chord, lift at −5°, 0° and +5° was −146.996, approximately 0 and +146.996 N/m. At +5° the section axes gave Fx = −12.2564 N/m, Fy = 146.485 N/m and Mz = 38.4018 N·m/m. The zero-angle chordwise residual of 0.270 N/m illustrates discretization error.
- At +5°, 48, 96 and 192 panels per side gave NACA 0012 lift coefficients of 0.596881, 0.599983 and 0.601507. An independent symmetric Joukowski contour gave 0.591458, 0.594474 and 0.595948 against the analytic value 0.597399. This checks convergence within the inviscid model. No experimental validation is implied.
- `zima_airfoil_ui_contract` recreates the native Sketch, extrudes and reopens the Part, compares section and Sketch pressure at quarter chord, opens an Assembly layout with valid and invalid profiles, checks CSV values, playback and return to Modeling. It covers light and dark themes and cs, en, de, fr, it, pl and ru. Use `ZIMA_AIRFOIL_CAPTURE` for local output. The section pressure differed from the Sketch by about 0.0000014 Pa in this fixture.
