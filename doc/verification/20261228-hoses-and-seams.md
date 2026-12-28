# Sweep flexibility and resistance seams

Windows x64 development build after the signed 2026122802 package. Both
features require the newer reader. The package and release tag are unchanged.
OCCT 8.0.1, Qt 6.11.0, MSVC Release. Linux was not run.

## Hose or cable

- `zima_cpp_flexibility_tests` checks a ribbon across four lanes at 3,001
  stations. The fixed span stays in place. The other span keeps 100 mm
  of centreline length within the linear tolerance at three repeated
  displacements. The lane spacing stays constant. The same curved rail
  represented as one cubic or two pieces split at one quarter yields the
  same positions and tangent rotations within 0.0001 mm and 0.00001
  respectively. A semicircle of radius 50 reaches its straight limit at
  50π − 100 mm of travel. A rejected bend retains the accepted pose.
- `zima_cpp_body_flexibility_tests` uses solid 2D and 3D Sweeps, an explicit
  0.002 mm document tolerance, radius limits, metadata Undo/Redo and native
  save/reopen. The open interpolating 3D spline has four grips. Test both
  automatic and imposed tangent directions at −2, +1, −1 and 0 mm. The
  clamped route refuses to straighten through an incompatible tangent.
- On this machine one run prepared the straight 2D and 3D examples in
  11.35 and 11.96 ms. Five successive changes took 11.82 and 13.48 ms
  respectively on 14,950 display vertices. These figures include display
  buffer updates and exclude GUI paint and GPU readback.
- `zima_cpp_spatial_motion_tests` maps a hose to a prismatic joint with ratio −1.
  The joint refuses travel beyond tautness, accepts 0.5 mm and rejects a
  4 mm step violating the 10 mm bend radius. The test compares the rigid
  poses, hose coordinate and vertices against the earlier accepted state.
- `zima_cpp_hose_ui_contract` supplies an actual Sweep face to the editor,
  starts the temporary trial and sends press, move and release events to
  the View. Check two successive deflections, the straight stop, translated
  feedback, OK, Cancel, unchanged OK and Undo/Redo without a solid rebuild.
  The face is supplied to the selection handler directly. The test does
  not exercise pixel picking, arbitrary end rotations or self-contact.

## Resistance seam

- `zima_cpp_assembly_weld_tests` checks the contact area for a 60 mm
  straight seam of width 4 mm, then extends it with a tangent quarter
  circle of radius 3 mm. It also checks a closed rectangular path with a
  central opening, excess width, missing Sketch, branching and duplicate
  contact with reversed faces. Sketch edits invalidate the patch and
  preserve the last guide. Test Undo/Redo, serialization, restored
  sources, regeneration and unchanged Assembly mass.
- `zima_cpp_assembly_weld_ui_contract` uses two overlapping 2 mm sheets.
  Create a seam and undo, redo and undo it again. In the second run,
  a four-spot bond is replaced by a 24 × 4 mm seam. Its closed contact
  measures 96 + 4π mm². The same study meshes and solves with this one
  patch, no solid deposit and no added mass. A native Assembly copy with
  both Parts reopens and regenerates. Check unchanged OK, Undo/Redo and
  Cancel after a width edit. This verifies the ideal bond workflow only.
- `zima_cpp_symbol_integration` checks the symbol family, leader side,
  width and length, and a Drawing containing both seam and spot symbols
  before and after reopening. The symbol document, placement, drawing
  and GUI contracts also pass.

## Compatibility and localization

Existing spring records keep versions 1 and 2. Only a hose uses version 3.
Only a seam adds the version 1 Sketch reference within Assembly payload
83. The factory welding symbol has 74 variants. Start templates, new
document options and legacy weld conversions pass. No customer files
were converted. Older binaries cannot interpret the new record types.

The localized GUI runs cover cs, en, de, fr, it, pl and ru. The translation
contract and website check pass. The latter verifies native captures,
1,598 HTML pages and 52,511 local references. The example archive was
extracted separately. All four flexible Parts, both sheet Parts and the
Assembly opened and regenerated with the development CLI.
