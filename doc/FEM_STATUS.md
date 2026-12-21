# FEM: released scope and remaining work

## Member FEM in the 3D view

Use **FEM → Create member FEM** in a Part or Assembly. Select a Body
in the reference field and pick its sketches in the view. Checking a Body
in the list includes its eligible sketches. Assembly sources can include a
skeleton Part. Lines and circular arcs use authored endpoints and occurrence
transforms in millimetres. Display IDs are temporary. Saved joint conditions
follow their source anchors.

The analysis view replaces the CAD presentation while active. The model
tree stays available. Right-click a study and choose **Activate** to switch
between studies. Click an item in the tree or the view to select it.
Double-click a node to edit its joint, or a support, force or moment symbol
to edit that condition. A hinge connects members and does not anchor a node
to ground. Straight members start with hinged joints. Arcs require a frame.

**Study settings…** below the selection tool changes the joint model or
resets a study to choose different sources. Confirming a reset discards the
previous section assignments, loads, restraints and measurement points.
Cancel preserves the saved inputs. Recalculate after reopening a study.

**Pinned support** restrains all translations. **Roller support** permits
translation along the selected global axis and restrains the other two.
Both allow rotation. **Clamped support** restrains all six frame degrees of
freedom. **Custom restraints** preserves independent combinations, including
a single normal restraint. **Lock all Z** acts on translation alone.

Solid and member FEM draw support symbols and load arrows in logical
screen pixels. Each symbol stays at its own attachment in orthographic
and perspective views. Its direction follows the model when orbiting.
Picking uses the visible strokes. Region boundaries retain model scale.

**Calculate** displays signed axial-force markers on the members. The zero
label covers |N| ≤ 1e-8 N. Inspection reports the calculated force and mean
axial stress N/A in MPa, without the bending contribution. Frame inspection
also reports both local end moments. Pick a node for global displacement,
reaction, rotation and reaction moment as applicable.

Switch **Axial stress |N/A| [MPa]** on to colour members by the magnitude
of the mean axial stress. The legend runs from zero to the largest
magnitude in the current solution. The signs distinguish tension and
compression, including during deformation playback. An arc uses the
midpoint axial force, so this display cannot identify the maximum combined
stress along a bent member.

**Show deformation** draws the solution over an optional dashed original.
For a frame without self-weight, linear axial interpolation and cubic Hermite transverse
interpolation use the solved end displacements and rotations. The initial
display factor targets a peak of one tenth of the bounding-box diagonal,
including intermediate samples along bent members. It never scales the
reported results. The shared deformation player interpolates the static
solution for display and video. A scale of 1 shows actual displacements.

The Windows GUI contract `zima_cpp_wire_fem_ui_contract` exercises both
selection orders, two sketches, two independently placed occurrences of
one Part, support and section editing, forces, moments, Cancel, Undo/Redo,
native readback, unchanged confirmation and switching themes. It checks a
450 N frame reaction and the 25 kN left reaction of the Warren bridge,
member inspection before and after deformation, and player OK and Cancel.
The storage test checks both bridge reactions and exercises constant
curvature, reversed endpoints and bending between stationary nodes.
The [guide](guides/fem.md#warren) includes a capture of the solved model.

## Gravity and cable hangers

**Gravity…** adds optional self-weight to one study. Set the density, use
an acceleration preset or enter a custom value, then select an axis or enter
azimuth and elevation. Check the arrow in the model before confirming.
A numeric section area is sufficient. The frame solution includes the
particular displacement field for a uniform load and condensed end releases.
Weights of pin-truss members and straight ties are split between end nodes.

**Cable…** assigns straight members a tension-only law and an initial tensile
force in newtons. A slack cable contributes no stiffness. No bending moment is
transferred by the cable. This static approximation omits sag and geometric
stiffness. The deformation player can illustrate the solved state. Studies
with cables cannot use linear superposition, modal or harmonic analysis.

Part 68 (payload 91) and Assembly 59 (payload 73) retain both settings.
Older supported studies open with self-weight off and ordinary sections.
See the [bridge walkthrough and checks](development/20261221-member-cables.md).

## Thermal expansion and measurement points

**Thermal expansion** sets the temperature change ΔT in kelvins and the
linear expansion coefficient α in units of 10⁻⁶/K for one or more members.
For example, enter 12 for 0.000012/K. Cooling uses a negative ΔT. Set ΔT
to zero to clear the load. The static solve combines uniform thermal strain
α ΔT with mechanical loads. For an element of length L and axial rigidity
EA, the axial force is EA times the difference between axial extension
divided by L and free thermal strain. The same initial strain enters the
support reactions. This model does not solve heat flow or thermal gradients
across a section.

**Measurement point** attaches to a node or to a fraction of a member's
length, measured from its first end. Pick the location and adjust the
percentage if needed. Frame displacement uses the solved element end
translations and rotations. The marker follows the displayed deformation
while its reading uses the actual displacement.

Part 67 (payload 90) and Assembly 58 (payload 72) store the thermal inputs
and measurement locations per study. Earlier studies open without thermal
loads or measurement points. Conversion runs in memory until explicit save.

## Library and assembly profiles on selected members

**Assign section** applies the same profile to the selected members.
Each member remains independently editable. Use **Choose from assembly…**
to select a Part occurrence in the model or the list. The study keeps a
snapshot of the named centroidal outline in millimetres. A change to the
source Part requires choosing it again. Each assignment stores a one-based
index and an angle in degrees. Zero denotes a numeric section.

The first sketch in the first body supplies one closed region with optional
holes. The area and central second moments are integrated along the authored
lines and circular arcs. The frame uses the principal moments and the sum of
the principal axis angle and the chosen rotation. The torsion constant is a
separate engineering input. The outlines at midspan are hidden while showing
deformed results. Changing the numeric area or principal moments detaches
the affected profile.

## Circular members in sketch frames

The mesh uses transformed sketch radii and signed sweeps in millimetres.
Intersections use the supporting lines, planes and circles with a 0.001 µm
distance tolerance. A span between actual connections keeps its authored
identifier. The study retains the existing anchor contract, which rejects
multiple spans between the same pair of nodes and ambiguous repeated
intersections. Rebuild the study explicitly to add arcs to an older selection.

A circular span requires a rigid frame. An even number of straight
Euler-Bernoulli elements limits each turn to 2.5°. Parallel transport
from the midpoint sets the section axes. Only physical joints are exposed
in the editor. The solver recovers mid-arc axial force by projecting the
two adjacent chord forces onto the tangent. End moments use the transported
axes at the actual ends. Internal displacements are transient and drive
the deformed centreline. Use slender members under small displacements.
This approximation does not resolve local stress across a tight bend.

For a 100 mm radius cantilever with a 90° turn and a pure end couple M,
the reference rotation is πMR/(2EI). Tip displacements along the starting
radius and tangent are −(π/2 − 1)MR²/(EI) and −MR²/(EI). Maximum relative
errors across these three components at step limits of 15°, 7.5° and 2.5°
were 0.482%, 0.158% and 0.024%. The Windows regression also checks a
reversed sweep, a vertical tangent, transverse loading and a rotated section.

## Nodal moments in sketch frames

The [frame example](guides/fem.md#frame) uses the same sketch sources and
member splitting as the axial truss. Straight members start with hinged joints.
A frame may mix rigid and hinged nodes. A pin releases both bending moments
and torsion at every incident end. The other end retains its condensed
bending stiffness if rigid. A rigid connection equates member-end rotations
at the node. It allows rotation of the joint unless the user restrains it.
No auxiliary arm or arbitrary second node is needed for an applied couple.

The linear static Euler–Bernoulli model has three translations (mm) and
three small rotations (rad) per rigid node. Forces (N), nodal moments (N·mm),
restraints and reaction components use world axes. The local x axis follows
the segment from end 1 to 2. At zero roll, y follows world Z crossed with x.
For a vertical member (cross product norm at most 1e-10), use x crossed with
world X instead. Normalize y and set z to x crossed with y. Positive roll in
degrees rotates y towards z. Enter the principal second moments Iy and Iz
and the Saint-Venant torsion constant J in mm⁴. Use MPa for E and G.
The initial values for a new frame assume a solid square with the initial
area A, Iy = Iz = A²/12, J ≈ 0.140577 A², and G = E/2.6. Verify all five
properties independently when changing material or section.

The member stiffness sums the axial EA/L and torsional GJ/L modes and
two bending modes per principal plane. Each bending plane uses EI/L for
the difference of the two end rotations and 12EI/L³ for transverse
displacement relative to the mean end slope. End moments M1 and M2 are
work-conjugate nodal actions in the local axes. They can have opposite
signs under a constant bending moment. The model omits shear deformation,
individual end releases at a common node, geometric nonlinearity, buckling and yielding.

Part 66 (payload 89) and Assembly 57 (payload 71) store separately identified
member studies with their own supports, loads, joint types, sections and angles.
The previous single study opens as study 1. Earlier trusses retain pin joints
and earlier frames retain rigid joints. Opening converts in memory, and only explicit saving writes
the current format. Recalculate to obtain results. Switching back to pin
joints and confirming discards frame-specific inputs. Cancel preserves
the previous study.

### Frame verification on Windows, 2026-12-20

- The sketch solver tests check both signs of a combined end couple against
  the cantilever rotations ML/EI and TL/GJ and deflections ML²/(2EI).
  They also cover a transverse force, a 90° section roll, an inclined
  member in torsion, a rigid corner and an unrestrained rotation.
- The storage and dialog tests cover Part and Assembly, reordered sources,
  validation, Cancel, unchanged OK, Undo/Redo and native readback. The
  13-node, 23-member bridge retains the two 25 kN reactions in truss mode.
  The frame variant fixes all rotations at node 1 and adds 100 N·m at node 3.
  The seven language runs check vertical balance within 1e-5 N and moment
  balance about Z within 0.01 N·mm. The study workflow adds zero Body
  calculations. Closing the dialog does not store a solution.
- Compatibility checks include the published v9 fixtures, the earlier
  truss, and copies of assemblies with deposit and spot weld studies.
  All 4,000 factory files including eight start templates were converted
  from repository versions. For seven pressed wing nuts and fourteen
  formed-nose washers, regeneration already differed from stored reference
  data in the old inputs. Native round trips preserved the stored data.
  Full regenerations of the original and converted files produced identical
  bytes for each pair. The conversion does not resolve the pre-existing
  difference between cached and regenerated references.
- The latest runs of all 29 selected Windows checks passed, including
  template creation, FORM geometry, feature sides and localization.
  Native Linux runtime and packaged release verification remain outstanding.

## Assembly FEM in Windows 2026121301

Use the [Assembly guide](guides/assembly-fem.md) and
[selection and calculation scope](development/20261212-assembly-fem-selection-scope.md).
Linear static studies use T4 or T10 meshes. Whole occurrences and individual
resulting Bodies retain their identity and Part material. Explicit bonded
pairs transfer load at a common surface. Placement constraints alone do not
connect the meshes. Assembly studies do not provide the Part thermal modes
described below.

## Part FEM baseline from 2026-11-22

**Basic FEM is implemented and available in signed
Windows [2026112205](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026112205).**
Older entries describing FEM as only a proposal are superseded by this status.
The release tag and portable package contain the complete matching C++ source;
`main` is the normal development and push branch as agreed on 2026-12-10.

## Available workflow

Create a FEM Body within a Part, select its source Body, assign the Part material
and choose the analysis in FEM Body properties. Define conditions, explicitly
generate the volume mesh and run Calculation from the right FEM toolbar.

| Area | Delivered capability |
| --- | --- |
| Mechanical analysis | Small-displacement, isotropic linear-elastic statics with restraints, forces and pressure; pressure can use Body faces or bounded planar/projected Sketch areas. |
| Thermal analysis | Steady-state conduction using the Part material's conductivity, surface heat power on Body faces or bounded planar/projected Sketch areas, ambient temperature and uniform exterior convection. |
| Thermal expansion | Optional one-way small-strain coupling using the material expansion coefficient, stress-free reference temperature and mechanical restraints; heating-induced displacement and stress. The separate thermal mode excludes force and pressure; combined mode includes them. |
| Combined analysis | One-way steady-state thermal expansion plus force, pressure and mechanical restraints in one calculation, including overlapping projected load regions. |
| Distance measurement | Persistent references to two measurement points; original distance, deformed distance and signed change, independent of magnification/animation, with reference repair and remeshing checks. |
| Meshing | Native Gmsh tetrahedral volume meshing of the actual solid, including quadratic T10 elements, validity checks and explicit mesh/solver progress. |
| Results | Displacement, von Mises stress and temperature color maps, extrema and point inspection; static deformation animation with magnification and an optional transparent original. |
| Measurement point | A separate placed FEM object with persistent position/references. Mechanical results report ΔX, ΔY, ΔZ and total displacement; pure thermal results report temperature, and enabled thermal expansion reports both. Moving the point reuses the solution and interpolates within the T4/T10 element without remeshing. |
| Document workflow | Native FEM definitions, settings, conditions, measurement points and distances, with creation/editing, Cancel, Undo/Redo and save/reopen checks. |

## Verification and publication

- [Combined FEM and distance workflow](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/FEM_COMBINED_AND_DISTANCE.md)
- [Combined FEM verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-combined.md)
- [Thermal expansion workflow](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/FEM_THERMAL_EXPANSION.md)
- [Thermal expansion verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-expansion.md)
- [Thermal and measurement workflow](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/FEM_THERMAL_AND_MEASUREMENT.md)
- [Mechanical pressure verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-pressure.md)
- [Displacement and stress result verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-results.md)
- [Deformation animation and inspection verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-result-inspection.md)
- [Thermal equations, measurement interpolation and GUI verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-thermal.md)
- [Signed Windows publication evidence](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/0add2820f4c0eb65e492363ce8cd25a84e6c6051/doc/verification/20261122-windows-2205-publication.json)

The published package passed native/GUI checks, loading of 1,185 factory assets,
signature/trust checks, fresh public download verification and production-updater
verification. These are finite Windows checks, not a claim that every geometry,
load combination or mesh resolution has been validated. Windows and Linux share
the implementation; native Linux execution of this delivery remains unverified.

## Current limits

Thermal expansion is optional and uses mechanical restraints. It is one-way,
steady-state, small-strain thermoelasticity with constant isotropic properties.
Measurement points show temperature and the resulting displacement together.
Combined mode includes mechanical force and pressure; the coupling remains
one-way and does not feed deformation back into heat transfer.

Contact, plasticity, actual dynamics, transient heating, remote radiation,
prescribed-temperature boundaries and temperature-dependent material properties
remain separate work. Deformation animation illustrates a static load case;
it is not a dynamic simulation. Meshing quality does not by itself establish
solution accuracy: model-specific refinement and convergence checks still matter.
