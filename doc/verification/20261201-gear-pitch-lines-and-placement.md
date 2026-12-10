# Gear pitch-cylinder lines, field steps and cylinder-axis placement

Date: 2026-12-01. Baseline: `4a1f41e6d`. Windows Release, MSVC 14.51,
Qt 6.11 and OCCT 8.0.1. Linux was not built or exercised in this session.

## Behavior

Side views and axial Sections expose two independent pitch-cylinder generators
through Show/Erase. They use the existing axis presentation, with a 2 mm paper
overhang. Associative dimension supports use the actual axial endpoints, not
the display extension. A front view retains the pitch circle; an exactly axial
view does not offer a collapsed circle. Camera reprojection derives the lines
from the native descriptor, rather than retaining stale projected endpoints.

The descriptor carries the reference diameter, center, local axial direction
and both width endpoints through existing native annotation fields. There is
no schema change, mandatory conversion or template change. Source Body and
occurrence transforms apply to the complete descriptor. Hidden annotations
retain supports for already attached dimensions, following the existing contract.

Gear field increments are: teeth 1, module 0.1 mm, profile shift 0.05, rack
height/tip-radius coefficients 0.05, tip shortening 0.05, tooth-thickness
reduction 0.01 mm, widths 1 mm and angles 1 degree. The pair calculator's mate
shift uses 0.05. Typed values retain their established precision.

A gear-specific reference preparation assigns the first driving Axis reference
to local Z (TOP), before calling the existing placement resolver. It preserves
the selected direction, remaining axial translation/roll and numeric corrections.
Shared placement controls, equations and persistence were not changed.

## Verification

- `zima_cpp_mech_gear_geometry_tests`: passed, 83.97 s. Includes positive,
  negative and two-sided widths, three drawing scales, seven cameras, placed
  geometry, exact endpoint measurement and picking, source diameter/width
  changes, missing sources, camera reprojection and native annotation roundtrip.
  Axis fixtures cover canonical/oblique cylinders, both direction branches and
  three phase corrections, with one translation and one rotation DOF remaining.
- `zima_cpp_mech_gear_compound_tests`: passed, 25.62 s.
- Drawing dimension and annotation command gates: passed, 6.65 and 1.26 s.
- `zima_cpp_translations_contract`: passed, 48.02 s. The new Show/Erase label
  is translated in cs/en/de/fr/ru; actual dialogs were checked in all five.
- `zima_cpp_mech_gear_ui_contract`: passed, 67.75 s in the final product run.
  It exercises numeric arrows and precise typed input, pair calculator, real
  cylinder picking and Axis selection, coaxial preview, OK, save, Undo/Redo,
  regeneration and reopening/Cancel. The existing whole-Origin, read-only gear
  dimensions, editable widths and unchanged-OK checks remain active.
- Actual Drawing UI checks create side and axial Section views, toggle both
  pitch lines through Show/Erase, Undo/Redo, create associative dimensions of
  40 mm, reopen their native records and export PDF/DXF. The Section must
  contain real hatch geometry. Inspection and Show/Erase assert zero solid
  calculations. Screenshots were inspected after separating the fixture views.

GUI creation took 2806 ms and unchanged Properties/OK 634 ms in the final run.
These are observed complete operations on a small fixture, not speedup claims.
Logs and generated evidence are in `build/gear-view-20261201/` and
`build/cpp-windows-release/mech-gear-ui-contract/`.

The first cylinder GUI check picked an edge while camera animation was still
running; the fixture now waits for the camera before choosing a face. A second
check wrongly required +Z rather than the selected directed axis. The corrected
check verifies coaxiality and preservation of the chosen direction after OK.
No product calculation or supported branch was weakened to pass either check.

The tests do not establish exhaustive coverage of every broken/detail/cropped
Drawing combination. No helical material generation is enabled by this change.
