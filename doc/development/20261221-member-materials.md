# Member materials and joint masses

## Input and ownership

A new member study uses the source Part of each selected Sketch, including
the Part at an Assembly occurrence. A usable material supplies a name,
density, Young's modulus and shear modulus. When an isotropic shear modulus
is absent, a valid Poisson ratio permits G = E / (2 (1 + ν)). The study
keeps ordinary numeric inputs if a source lacks the required data.
An Assembly-owned Sketch can use a library material directly.

In FEM, **Member material** edits one member or a selection. The **Materials**
branch groups assignments for inspection and editing. Select **From library**
to load a native `.matz` file or **From Part** to read the current source
again. **Numeric properties** retains the current section values and uses
the study density. The assignment changes only the study. An existing
thermal load retains its authored expansion coefficient. Review this
coefficient when changing the material. An unloaded member can pick up
the new material's expansion coefficient automatically.

Part storage 69 (payload 92) and Assembly storage 60 (payload 74) save
the provenance, material name, selected axis, density and shear modulus
alongside the section's E. A joint stores its translational mass in kg.
Older supported studies open with their numeric values and zero added mass.
Loading leaves source files unchanged. A confirmed material is a snapshot.
Changing a catalog file or opening a tab cannot change the solution.
To choose another axis from a saved library assignment, load that material
again. The document only stores the values for the chosen direction.

## Directional data

The Part editor and Material Manager share a **Directional properties** tab
and the ordinary property table. They operate on one draft. The illustration
numbers the material axes. Fields preserve existing units and use MPa for
new moduli. Omit unknown measurements. In the member study, **Along member**
selects one principal axis. The preview marker follows the centerline.

| Member direction | Axial and bending E | Scalar G for torsion |
| --- | --- | --- |
| 1 | E1 | G12 |
| 2 | E2 | G12 |
| 3 | E3 | G13 |

This is a beam approximation. A general orthotropic torsion problem can
depend on both transverse shear moduli and the section shape. G23 and
the three Poisson ratios remain available in the material record. This
change does not introduce orthotropic solids, general off-axis properties,
rolling shear or a strength check.

## Factory reference data

Keep the [original density conditions](../verification/20261206-wood-polystyrene-materials.md).
Each added stiffness record has its own `ELASTIC_SOURCE`. The table values
are representative and the supplied product may differ in density, grade,
moisture and test conditions. Use product measurements for design.

- The four fastener classes use [typical elastic and expansion coefficients for steel](https://eurocodeapplied.com/design/en1993/steel-design-properties).
  The class label does not specify those coefficients.
- Timber axes are longitudinal, radial and tangential. [Norway spruce, table 2-1](https://pure.tue.nl/ws/files/3236576/201010274.pdf#page=37)
  supplies all nine constants. [TräGuiden, Scots pine](https://www.traguiden.se/om-tra/materialet-tra/traets-egenskaper-och-kvalitet/mekaniska-egenskaper1/elasticitets--och-skjuvmodul/)
  gives a sample at 10% moisture and 550 kg/m³. The [beech and oak data in table 2](https://www.woodresearch.sk/wr/202002/15.pdf#page=4)
  refer to samples at 890 and 690 kg/m³. Keep those conditions distinct
  from the nominal densities in the catalog.
- [OSB/3](https://www.chadwicks.ie/media/supporting_document/8734_1_607984b74133c.pdf#page=5)
  uses the major and minor in-plane tension/compression moduli and panel
  shear. These values do not model out-of-plane panel bending.
- [XPS stiffness data](https://pmc.ncbi.nlm.nih.gov/articles/PMC7023555/)
  use extrusion, transverse and thickness axes. B2 and RB-GK are proxies for
  the nominal 30 and 37 kg/m³ entries.
- For the four EPS densities, the [NCHRP geofoam correlation](https://michiganfoam.com/wp-content/uploads/2019/03/nchrp_w65.pdf#page=65)
  gives a preliminary small-strain estimate E = 0.45 ρ − 3 MPa with ρ in
  kg/m³. The estimate G = E / 2.2 assumes ν = 0.1. Only one reference
  direction is provided. Verify stiffness with the foam supplier.

Run `tools/prepare-wood-polystyrene-materials.py --check` and
`tools/localize-material-property-descriptions.py --check` to verify the
factory catalog.

## Mass and verification

**Point mass** attaches kg to a joint. Zero clears the value. The gravity
dialog shows total mass, added mass and the center of mass. Numeric
members use its density even when self-weight is off. Circular members
use arc length and the centroid of the circular line. A point adds its
weight only with gravity enabled. Its inertia always enters the three
translational degrees of freedom in vibration analysis. It adds no rotary
inertia. An assembled mixed mass matrix cannot be rescaled with a single
density slider.

The axial benchmark uses a 1 m bar with area 100 mm², E = 70 GPa and
density 2700 kg/m³. Its mass is 0.27 kg. Constrain one end and allow
only axial motion at the other end, where a 1 kg point mass is attached.
The centroid measured from the support is 1135 / 1.27 mm. The consistent
axial mass at the free node is 1 + 0.27 / 3 kg. The first frequency is
sqrt(7,000,000 / 1.09) / (2π) = 403.326 Hz. For 3.71 m/s² along the bar,
the support reaction is −1.27 × 3.71 N. These checks cover inertia,
gravity and the 2% damped response to a 42 N harmonic force.

Windows checks covered all 64 factory materials, edits in seven languages,
a mixed-material arch bridge, a skeleton occurrence, numeric fallback,
Undo/Redo and Part and Assembly roundtrips. The version 9 fixtures exercise
the existing conversion chain. All 4,000 factory inputs including the
eight templates passed native readback. Seven PWN and fourteen NTW models
retain their saved reference geometry. Regeneration from authored history
gave byte-identical results before and after the conversion for each of
those 21 inputs.
