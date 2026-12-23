# Bearing families and the linch pin

The rolling bearing pages supply the dimensions to the native authoring tool.
Run `zima_engineering_families bearings <empty staging folder>` from the repository root.
Use `verify-bearings` with the rolling library root to retest the installed files.
A rolling bearing generic identifies the series and closure, for example
`BB-ISO15-2RS-generated.prtz`. The default size belongs to the Family row and
stock value. Keep the published document and row IDs when renaming a generic.
An Assembly or Drawing with a missing former factory path can resolve the
same document under its shorter name. Existing files take precedence.

The Family row designations include the closure suffix. Only the mounting dimensions
and the type of closure are intended for product selection. The reference models
use simplified raceways and rolling elements. The needle cage uses two rim bands.
Mass is based on the geometry and the template steel density, including the
schematic seals. Do not use it to predict supplier weights, contact loads or life.

## Ring mounting corners

For the seven ring families, the final column in the rolling bearing data is
`R` in millimetres. It drives one native Fillet on the two bore edges and the
two outside diameter edges of the ring Body. The closure variants share the
open bearing's mounting dimensions. The needle cage has no rings.

The model uses a circular section with R equal to the catalogue minimum
mounting chamfer dimension. A supplier's actual edge profile may differ.
The maximum shaft or housing shoulder radius is a separate catalogue value.
For example, [NSK 6306](https://www.nsk.com/engineering/products/bearings/ball-bearings/deep-groove-ball-bearings/single-row-deep-groove-ball-bearings/6306-apn.html)
lists 1.1 mm for the minimum chamfer and 1 mm for the maximum shoulder radius.
Other catalogue references include [6205](https://www.nsk.com/eu-en/engineering/products/bearings/ball-bearings/deep-groove-ball-bearings/single-row-deep-groove-ball-bearings/6205-apn.html),
[51105](https://www.nsk.com/eu-en/engineering/products/bearings/ball-bearings/thrust-ball-bearings/single-direction-thrust-ball-bearings/51105-apn.html), [NU205](https://www.nsk.com/engineering/products/bearings/roller-bearings/cylindrical-roller-bearings/single-row-cylindrical-roller-bearings/nu205em-apn.html),
[HR30205J](https://www.nsk.com/engineering/hr30205j-apn.html), [22206](https://www.nsk.com/engineering/products/bearings/roller-bearings/spherical-roller-bearings/22206ce4-apn.html)
and [SKF 22205 E](https://www.skf.com/productcatalogue?designation=22205+E).

On Windows, both the fresh generator and the installed library passed
`verify-bearings` for all 216 members. The checks include the four toroidal
corners per ring-equipped member, their axial positions, the remaining
cylindrical seat lengths, the mounting envelope and the contact checks below.
All eight published document IDs and 216 Family row IDs were retained.
References to the sharp edges consumed by the new Fillet may need repair.

## Rolling contact update after Windows build 2026122301

For the open, 2Z and 2RS radial families each ball revolves about its own line
parallel to the bearing axis. Thrust balls retain radial axes. The elliptical
groove section has semiaxes q and q √1.025 for a ball of radius q. Its two
contact poles are q from the center and have meridian curvature radius
1.025 q. Cylindrical rollers span the race gap. A tapered roller revolves
about the bisector of the two race generators. The two barrel rows use the
same outer sphere as the race and a tangent inner cone on each side.

Separate native Bodies keep the rolling elements independent of the rings at
tangency. Only the rubber seal Body in the 2RS family is black. The needle set
has no rings and runs on the specified shaft and housing diameters. These are
nominal reference models without operating clearance, strain or motion.

The seven revised Parts retain their document, first Body, history, Sketch,
Family and surviving curve identities. The replacement groove ellipse has a
new identity. References to the former circular groove may require reselection.
The authoring command creates new documents and must run in an empty staging
directory. Do not copy freshly generated identities over published Parts.

The Windows verifier probes both contacts for every rolling element on each
regenerated solid at a tolerance of 0.000002 mm. This covers 3,990 race contacts
and 192 needle envelope points across 216 members. On the seven revised default
sizes, an independent OCCT distance and common-volume check used one element
per row against each ring and closure. The maximum measured race separation
was below 0.000001 mm and no positive overlap was found. These checks cover
the simplified geometry only.

## Dimensional sources

The 60, 62 and 63 series selection uses the envelope plan in ISO 15, with dimensions
cross-checked in [NSK C](https://www.nsk.com/content/dam/nsk/common/catalogs/ctrgPdf/bearings/e1103c_partc.pdf).
[SKF 6270 EN](https://www.skf.com/binaries/pub12/Images/SKF%20Explorer%20deep%20groove%20ball%20bearings%20with%20RSL%20and%20RSH%20seals_6270%20EN_tcm_12-179206.pdf)
provides the series and closure ranges. 2RS denotes the generic double seal.
The general tables deliberately do not identify a particular seal product.

## Linch pin

The linch pin uses one round wire turn in two installed positions. A pitch and
radial law project the seat displacement onto the helix frame. The two blind
seats, asymmetric head and spring shape are design assumptions for visualization.
The model does not calculate preload. The two pin ends remain at their respective
seats when switching positions. Existing document and Family member IDs are kept.
The changed spring features replace the former torus.

Windows checks covered all 216 bearing members, analytic cylinders, envelopes,
solid counts, valid BReps, stock and density-derived mass, all eight linch pin
configurations and all four standard copies. Pin library tests include occurrence
replacement, history, persistence and both live and reloaded BOM values for a
shielded ball bearing and a tapered roller bearing. The filter smoke check in
Edge covered decimal commas, ranges, combined columns, no matches, reset and
independent tables. Linux verification is pending.
