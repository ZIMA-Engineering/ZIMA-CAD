# Assembly weld limits and input verification

## Scope

Windows Release, MSVC, OCCT 8.0.1. The checks below cover the shared C++
implementation and the Windows user interface. Linux was not run. The
[command guide](../ASSEMBLY_WELDS.md) describes the supported joint types.
[Moving fittings](20261228-component-inputs-and-flexible-routes.md#moving-fittings-in-a-spatial-mechanism)
describes the separate mechanism input and its rotation convention.

## Geometry and references

- `zima_cpp_assembly_weld_tests` checks pattern identity, pitch changes,
  excluding and restoring a copy, paired bevels, cylindrical contacts,
  independent end references, save/reopen and Undo/Redo. It also checks
  suppression, retention of the last resolved planes and repair.
- A 2 mm throat gives a right-angle triangular section of 4 mm². Two
  planes 200 mm apart yield 800 mm³. Rotating the stop through 15° gives
  an axial span of `200 / cos(15°)`. The test checks volume, both contact
  areas and the two-sided result. A square cut at one plane changes the
  volume by the section area times the transverse centroid displacement
  times `tan(15°)`. A mixed vertex and edge pair moves from 50 and 250 mm
  to 60 and 260 mm when the stop moves. Parallel edges, reversed limits
  and an unknown serialized mode fail validation.
- `zima_cpp_assembly_fem_sources_tests` checks the placement and material
  source of rotated pattern copies. `zima_cpp_fem_assembly_calculation_tests`
  checks tetrahedra of both orders, area and shared nodes for the inclined
  limits. Only the two joint faces transfer load. The stop stays independent.
  The storage and inserted-stock contracts also passed.
- `zima_cpp_assembly_weld_ui_contract` exercises the real Properties window,
  picking on a pattern, replacing and clearing limits, inspection, Cancel,
  unchanged confirmation and symbol choice. Dialog captures cover Czech,
  English, German, French, Italian, Polish and Russian.

## Isolated assembly check

A local test copy used 14 Part documents. Regenerating the original four
definitions produced approximately 98.12, 34.36, 6.61 and 16.96 g. The first
three cases exercise a bevel across a bend, a groove next to unrelated
curved edges and an inside fillet arc. A separate experimental layout
expanded the joints to 51 definitions. All 51 regenerated after reopening,
including two runs with face limits. Their combined modeled mass was
1.77833 kg. A CLI open, explicit Regenerate and Save took 4.57 s in one
run. Two GUI picks took 45 and 46 ms including event processing. Cancelling
left the document revision unchanged. These observations describe one
workstation and fixture.

Front, rear and detail views showed remaining gaps near small bend
transitions. In a later input revision a further joint extended beyond
the selected support and the two source solids intersected by about
1,757 mm³. The trial sizes and joint layout have no fabrication approval.
The solid count does not establish a leak-tight enclosure. The source
documents and local preview images remain outside the repository.

## Compatibility and other regressions

The Assembly stores optional versioned weld and mechanism inputs. Existing
Part and factory library definitions are unchanged. Rewriting and reopening
the native start templates produced byte-identical files. Both GUI contracts
for metric start templates and new document options passed. The storage test
covers the version 9 baseline. A separate CLI check opened, regenerated,
saved and reopened copies from `ZIMA-CAD-2026120901` (metric Assembly
template) and `ZIMA-CAD-2026122802` (Mitred-frame, Spot-lap and Spherical-4R
with dependencies), then regenerated them again.

The spatial motion, pose, four-bar, valve train, flexibility, Body flexibility
and hose dialog checks cover the fitting changes. Other checks exercise
protected Part activation, Unicode STEP import and the File Manager catalogue
and websites. A local HTTP server verified downloaded model bytes through a
user-added supplier page. The reported live supplier URL was unavailable.
The translation contract passed. The generated guide check covered 1,598
pages and 52,525 local references in seven languages.
