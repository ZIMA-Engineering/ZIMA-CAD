# Member self-weight and straight ties

The **Gravity…** and **Cable…** actions belong to each member study. Both
reuse the source sketch, occurrence and split-span bindings. Toggle self-weight
to compare a structure under the same externally applied loads. Assign a cable
to change the constitutive law without replacing geometry, profiles or supports.

## Arch bridge walkthrough

Open [Arch-Bridge.prtz](../../www/0300-documentation/work-examples/07-ARCH-BRIDGE/Arch-Bridge.prtz)
and activate the first 3D frame study. Use **Cable…**, select Y-aligned
members, check that the ten vertical hangers are selected and leave the
initial force at 0 N. Confirm and calculate. Inspect a hanger to see its
tension state. To undo the assignment on selected members, clear **Cable**
in the same dialog. The original section, including its bending properties,
remains in the study.

Open **Gravity…**, enable **Include self-weight** and select −Y for the
level example. The direction is expressed in the model axes. Azimuth runs
from +X toward +Y, elevation from XY toward +Z. With the deck along +X and
up along +Y, a grade rising by 5° along +X requires azimuth −95° and
elevation 0° if the deck is modeled horizontally. Gravity then has a
negative X component. Use −85° for the opposite grade. If the geometry
is already inclined relative to the world, keep gravity vertical to avoid
applying the slope twice. The arrow shows the direction of acceleration.
It does not represent a support, a point force or a contact plane.

Earth, Mars and Moon buttons fill the editable acceleration field in m/s².
The density in kg/m³ applies to the whole member study for self-weight.
The dialog reports the sum of member masses and the corresponding weight.
Use a suitable effective density for the modeled sections. Material volume
is the sum of area times length over the spans. This idealization omits node
overlap corrections, connection hardware, surfacing and equipment. A numeric
area works as well as a library section. Modal analysis retains its separate
density and neglects static prestress.

## Equations and limits

For area A in mm² and length L in mm the member mass in kg is ρ A L × 10⁻⁹.
Each circular member uses its authored radius times absolute sweep in radians.
The solver distributes that mass among its angular subdivisions. Chord
directions and bending stiffness converge with angular refinement.
The unit direction for azimuth a and elevation e is
(cos a cos e, sin a cos e, sin e). Weight is mass times acceleration
along this direction, independent of the camera.

A pin truss or tie transfers half of its weight to each end. This is a joint
load idealization even for a slack tie. It does not predict sag or a catenary.
A frame member receives the consistent uniform load. For transverse resultant
W, a fixed-end span has half forces and opposite couples of magnitude WL/12.
Releasing one rotation gives 3W/8 at the released end, 5W/8 at the rigid end
and a couple of magnitude WL/8 there. Releasing both rotations gives equal
forces and zero couples. The recovered displacement includes the quadratic
axial and quartic transverse particular solutions and the released slopes.
The reported axial force is the centre-section resultant. The static load
player includes gravity once in the constant response, independent of force
multipliers.

A tie has trial tension T₀ + EA (ΔL/L − αΔT). A positive result activates
its axial stiffness. At zero or negative trial tension the member is slack.
The active set rechecks all ties after each change. A singular equilibrium
or failure to converge produces no accepted solution. A tie releases only
its own rotations. Attached beams retain their joint conditions.
The initial tension is specified at the authored length and can redistribute
after equilibrium. Small displacements, no geometric stiffness and a straight
centreline are assumed. No modal, harmonic or superposed force-history
response is offered for studies containing ties.

## Native data

Part storage 68 (payload 91) and Assembly storage 59 (payload 73) add a
gravity block per study and a nullable initial tension per section. Null
denotes an ordinary member and zero denotes a tie without initial tension.
Earlier supported definitions convert to ordinary members with self-weight
off. Previously saved source files change only on explicit save. Results,
temporary trial states and display scales do not belong to the saved inputs.

## Reproducing the benchmark

Open the [ready-to-run example](../../examples/fem/Arch-Bridge-Gravity.prtz)
or run `zima_cpp_truss_storage_tests --write-gravity-bridge <new-path.prtz>`
with a new destination. The generator creates a 12 m bridge with two studies
of the same model, reads the file again, rebinds the studies and checks the
reactions. Study 1 uses 9.80665 m/s² and study 2 uses 3.71 m/s². Both use
−95° azimuth, zero elevation and ten initially unstressed straight ties.
The original bridge file is never edited. These test cases retain the hollow
tube areas of the original hangers. Replace those areas and the density for
an actual cable design.

An independent check assembled 12 by 12 local beam stiffness matrices in
Python with SciPy, rotated them into world coordinates, restrained translations
at the four ends and solved the sparse system directly. Each hanger has only
axial stiffness. All ten recovered forces were positive, so no slack member
needed to be removed for either gravity case. No Python dependency is needed
to run the C++ application.

| Acceleration (m/s²) | Reaction X (N) | Reaction Y (N) | Peak absolute nodal Y (mm) | Hanger tension range (N) |
| ---: | ---: | ---: | ---: | ---: |
| 9.80665 | 2864.035 | 32736.067 | 0.386362 | 1147.06–1957.46 |
| 3.71 | 1083.507 | 12384.536 | 0.146167 | 433.95–740.54 |

The nominal section takeoff gives 3350.90106 kg at 7850 kg/m³ in both cases.
It counts 24 m of bottom chords and two R8450 mm ribs in CHS 219 × 8,
plus ten verticals, twelve 3 m cross members and six diagonals in CHS 114 × 6.
Halving the angular step limit to 1.25° changed the Earth result to
0.386970 mm. These figures describe a small-displacement benchmark.
They do not certify a bridge or establish capacities.

## Windows verification, 2026-12-21

- All 41 selected CTest entries passed. Coverage included member and solid FEM,
  Part and Assembly persistence, version 9 fixtures, new documents from
  templates, factory FORM insertion, the arch bridge and translation catalogs.
  The member UI checks ran in all seven languages, including Cancel,
  confirmation without changes and Undo/Redo.
- All 4,000 factory assets and templates were rebuilt or rewritten from
  committed inputs and checked on native readback. Seven PWN and fourteen
  NTW fasteners retained their saved geometry. Complete regeneration from
  authored history before and after conversion produced byte-identical
  outputs for each of those 21 fasteners.
- A separate run with self-weight off applied 10 kN downward at each of ten
  deck nodes. Peak absolute nodal Y displacement was 1.33387 mm with frame
  hangers and 1.53186 mm with ten tension-only ties. Changing one central load
  to 30 kN upward left five ties slack and raised the peak to 9.46011 mm.
- Both gravity studies reproduced the reactions and displacements on reopening.
  A second native save reproduced the example file byte for byte.
  Linux and macOS builds were not tested in this run.
