# Welds, contacts and Body materials

## Native documents

Part 72 (payload 95) records an optional self-contained material on its
owning Body. An absent value follows changes to the Part material. Removing
an assignment restores inheritance. Derived copies follow the source.
Boolean targets and tools must inherit the Part material. Check the history
in both directions, including indirect use. Mass uses the individual
physical outputs and their densities. A heterogeneous occurrence can
supply a total mass without a uniform density. Do not infer moments from
an averaged density in that case.

Assembly 64 (payload 78) stores the ordered face pairs, corner choices,
fill mode, section slopes and direct-contact state. Earlier single-pair
welds do not acquire extra pairs or a different fill mode on opening.
Start templates and the four factory FORM definitions accompany this
change. No additional persistent files are required.

## Geometry and display

Use the first selected pair to anchor an ordered loop. Intermittent lengths
are measured on the entire route. A deposit may cross a junction. Closed
continuous routes can preselect the all-around mark. Symbol placement
copies the initial selection into an independently editable symbol.

Straight flare welds follow trimmed outside radii. Project the planar end
along its normal and clip the filled section to its extent. The outer-rim
option uses the exterior contour. V and single bevel grooves require real
planar flanks with a constant section. The root land remains outside the
deposit. End-to-end transitions apply only to square butt welds across a
positive gap and require corresponding contours. Coincident butt ends use
their actual overlap and add no mass.

The stress overlay draws the bonded region through the mesh. Direct
interfaces take the higher stress of the adjoining elements. Solid welds
use filler elements. Both use the current stress scale. A maximum in the
surrounding plate can exceed the values displayed on a spot. These plots
are mesh-dependent element results and do not establish allowable loads.

## Windows verification

- The 15 targeted CTest suites cover native document contracts, metadata,
  Body operations, mass, weld geometry, Assembly references, FEM and
  localization. Additional checks exercise different elastic moduli on
  repeated and nested Bodies and save, reopen, mesh and solve both groove
  types. Each groove balances 100 N within 0.01 N.
- The [four studies](../../examples/fem/README.md) were solved from saved
  assemblies with relative references. The spot, zero-gap butt, fillet and
  positive-gap butt tests also cover linear and quadratic tetrahedra.
- GUI checks include Body material selection and reset, Boolean locks,
  the model-file root, File Manager, weld editing, both template unit
  systems, study calculation and result overlays.
- Compatibility checks use disposable copies of released files and
  retained version 9 references. Keep the originals and prior releases.
  Earlier applications may be unable to read newly saved files.

Linux execution and physical validation against welded specimens were
outside this Windows verification.
