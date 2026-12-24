# FEM examples

## Welded assemblies

Copy the entire example folder to a writable project directory. Open the
assembly, activate its FEM study and calculate the mesh and deformation.
Switch to equivalent stress to inspect the connections. At a direct contact
the overlay shows the larger of the two adjacent element stresses. A weld
with a solid deposit uses the stress in the filler. The colour scale is
shared with the model. The projected contacts remain visible through the
surrounding mesh.

| Study | Joint and load | Reaction magnitude | Peak displacement |
|---|---|---:|---:|
| [Spot lap](Spot-lap/Spot-lap.asmz) | Two 120 × 40 × 1 mm sheets, four Ø5 mm spots and 2.5 MPa tension at the free end | 100 N | 0.11529 mm |
| [Mitred frame](Mitred-frame/Mitred-frame.asmz) | Four hollow rails cut at 45°, 1 mm normal gaps and 0.05 MPa on the rail opposite the support | 238.30 N | 0.03730 mm |
| [Hollow tee](Hollow-tee/Hollow-tee.asmz) | Two opposite fillets and two flare bevel welds, with 0.05 MPa transverse pressure on the post | 99 N | 0.00405 mm |
| [HEA table](HEA-table/HEA-table.asmz) | Four HEA 100 legs with fillet-welded feet, a butt-welded frame and 0.01 MPa on one rail | 1298.16 N | 0.00175 mm |

These are illustrative linear tetrahedral runs. Check reaction balance
first. Local maxima depend on mesh refinement and the idealised bonds.
The plots do not determine weld capacity or fatigue life.

## Arch bridge with cable hangers

Open [Arch-Bridge-Gravity.prtz](Arch-Bridge-Gravity.prtz). Under **FEM**,
activate **3D frame 1** for Earth or **3D frame 2** for Mars. Click
**Calculate** and **Show deformation**. All ten hangers carry tension.
The peak absolute nodal displacement along Y is about 0.386 mm on Earth
and 0.146 mm on Mars. Compare the numeric results because each view
automatically magnifies its own deformation.

Both studies represent a 5° uphill deck using a gravity azimuth of −95°
and elevation of 0°. No external point loads are applied. **Gravity…**
lets you change acceleration, direction and density. The model uses
the original tubular areas for the ties and neglects cable sag.
See the [equations and benchmark](../../doc/development/20261221-member-cables.md).

## Warren bridge

Open [Warren-12m.prtz](Warren-12m.prtz), right-click **FEM** in the Part tree
and choose **Truss from sketches…**. Click **Calculate truss**. This example
needs no separate study or material file.

The planar Warren truss spans 12 m and is 2 m high. Two sketches define 11
chord members and 12 diagonals. The cross-sectional areas are 2,400 mm² for
the chords and 1,800 mm² for the diagonals. E is 210,000 MPa throughout.

All 13 joints are restrained in Z. The left end is fixed in X and Y and the
right end in Y. Five interior bottom joints each carry −10,000 N in Y.
Symmetry gives a vertical reaction of +25,000 N at each support. The end
bottom chord carries +12,500 N and the adjacent diagonal carries
−12,500√5 N. The vertical displacement at midspan is about −1.99 mm.

Try changing the five loads to −5,000 N. Forces and displacements should
halve. Cancel to leave the stored inputs unchanged. OK and Save retain
inputs only. This is an instructional axial model with ideal pin joints.
It excludes bending, stability, connection design and self-weight.
