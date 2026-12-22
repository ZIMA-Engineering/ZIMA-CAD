# Bearing families and the linch pin

The rolling bearing pages supply the dimensions to the native authoring tool.
Run `zima_engineering_families bearings <empty staging folder>` from the repository root.
Use `verify-bearings` with the rolling library root to retest the installed files.
The Family row designations include the closure suffix. Only the mounting dimensions
and the type of closure are intended for product selection. The reference models
use simplified raceways and rolling elements. The needle cage uses two rim bands.
Mass is based on the geometry and the template steel density, including the
schematic seals. Do not use it to predict supplier weights, contact loads or life.

The 60, 62 and 63 series selection uses the envelope plan in ISO 15, with dimensions
cross-checked in [NSK C](https://www.nsk.com/content/dam/nsk/common/catalogs/ctrgPdf/bearings/e1103c_partc.pdf).
[SKF 6270 EN](https://www.skf.com/binaries/pub12/Images/SKF%20Explorer%20deep%20groove%20ball%20bearings%20with%20RSL%20and%20RSH%20seals_6270%20EN_tcm_12-179206.pdf)
provides the series and closure ranges. 2RS denotes the generic double seal.
The general tables deliberately do not identify a particular seal product.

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
