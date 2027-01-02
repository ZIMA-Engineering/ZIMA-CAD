# Printing a mechanism in place

The prototype accepts multiple calculated Bodies in one Part. The regression
compares a compound against independent pin and bush inputs and checks the
deposited paths. Process calibration and physical testing remain open.

## User workflow

Keep one print study, one plate and one simulation player. Offer a multi-select
list of calculated Bodies in the Part. Use a single material for the first
prototype. The user chooses how the selected items sit on the plate.

- **Print in place** keeps the relative transforms of every selected Body,
  including its height. An orientation change acts on the entire selection.
  Seat the lowest point of the set once. Never drop a captive pin onto the bed.
  Plan one interleaved layer sequence with shared obstacles and travel moves.
- **Separate objects** allows independent placement on the same plate.
  Check that footprints and supports fit. Initially print by layer.
  Completing one object before starting another would also require checking
  the swept envelope of the toolhead and gantry against finished objects.

PrusaSlicer makes a similar distinction between
[objects and parts](https://help.prusa3d.com/article/split-to-objects-parts_1751)
and documents the extra constraints of
[sequential printing](https://help.prusa3d.com/article/sequential-printing_124589).

## Implementation and remaining checks

- Part payload 104 (outer version 81) stores multiple Body IDs, print mode,
  minimum clearance and optional independent XY centres in the bed frame.
  A nonstandard study preset or simulation volume also selects this version.
  Earlier single-Body records map to one unshifted entry. A missing Body
  keeps its ID for repair. Repeated inputs and overlapping Boolean ancestry
  are rejected.
- Use [printer profiles](printer-profiles.md) to set the envelope, material
  choices and optional motion model. Automatic layout uses rows ordered by
  decreasing depth and a spacing of at least 3 mm. The user can adjust XY
  in millimetres from the bed centre. The gap field checks the model. It
  does not alter mating surfaces.
- The planner checks exact placed B-rep bounds and closest distances before
  preparing one interleaved timeline. Sections retain Body identity through
  the check for overlapping material on the same or adjacent layers. The
  support planner then considers the combined obstacles. The player and
  G-code writer consume the same transient result. Recalculate after reopening.
- Future work includes identifying the offending pair and layer in the view,
  process-specific deposited-strip checks, bridge and trapped-support
  diagnostics, explicit [support blockers](https://help.prusa3d.com/article/paint-on-supports_168584)
  and Assembly occurrence selection. The prototype cannot establish that
  a printed joint will move freely.

## Functional clearance and process calibration

Keep design intent in the model. Record measured process corrections by
printer, nozzle, material and print profile. Start with zero corrections.
A uniform scale also changes shaft spacing and pitch. Reserve it for
measured bulk shrinkage, with one common reference for the mechanism.
Apply separate signed XY contour and hole offsets in millimetres per side.
A positive hole offset enlarges the bore. A positive external offset grows
the pin. For a coaxial pair the new radial gap is the nominal gap plus the
hole offset minus the pin offset. Avoid compensating the same error twice.
Treat first-layer spread separately. Recheck thin walls and gear tips after
all offsets. Never rewrite the CAD dimensions from a printer profile.

See [OrcaSlicer precision settings](https://github.com/OrcaSlicer/OrcaSlicer_WIKI/blob/main/print_settings/quality/quality_settings_precision.md),
[filament calibration](https://github.com/OrcaSlicer/OrcaSlicer/wiki/tolerance_calib)
and [Prusa first-layer compensation](https://help.prusa3d.com/article/elephant-foot-compensation_114487).

### Gear pair example

Use the existing tooth thickness reduction and `parallel_pair_pitch`
calculation. For external, unshifted, straight spur gears with 20 and 40
teeth, module 2 mm, pressure angle 20° and centres 60 mm apart, a reduction
of 0.15 mm on each gear yields 0.30 mm total tangential backlash in ZC.
With the mesh centred in that play, the ideal normal separation at each
working flank is approximately `0.30 × cos(20°) / 2 = 0.141 mm`. At a
driven contact one flank closes. This estimate does not bound the gap at
the tooth tips, root fillets, end faces or bearings. Use the actual print
phase and check those surfaces. Any proposed change of phase or tooth
thickness must be explicit. Check engagement over a full mesh cycle before
accepting a change. See [SDP/SI gear backlash](https://www.sdp-si.com/D815/D815-Technical-Section.pdf#page=124).

## Windows experiment and validation plan

We sliced a 2 mm tall pin of diameter 10 mm inside a coaxial bush with an
18 mm outer diameter. Both sat on the plate. The current planner used ten
0.20 mm layers and a 0.50 mm road width. For each deposited segment we
measured the radial range of its centreline, expanded by half the planned
width. Travel moves contributed no material. The table shows the narrowest
remaining radial space in the nominal paths.

| CAD radial gap (mm) | Path gap (mm) |
| ---: | ---: |
| 0.00 | 0.0000, merged |
| 0.10 | 0.0978 |
| 0.20 | 0.1978 |
| 0.30 | 0.2977 |
| 0.40 | 0.3977 |
| 0.50 | 0.4976 |

`zima_cpp_print_job_tests` checks both boundaries on every layer of the five
separated pairs. The zero-gap probe had material crossing the interface and
no support warning. Preserve that input as a future rejection test for the
moving-pair mode. The results describe nominal computed paths only.

### Combined coupon

The local test Part uses a 100 × 22 × 3.2 mm strip with five vertical bores
20 mm apart. The pins are 10 mm in diameter and 6.4 mm tall. One through
five notches in the front edge identify the radial gaps in tenths of a
millimetre. Each notch is 1.2 mm wide and 2.5 mm deep on a 2.8 mm pitch.
The middle bore is 10.6 mm in diameter. The pins have no axial retention.
This test isolates radial freedom from bridging and overhangs.

Both the single Body containing six solids and the six-Body STEP import
reopened with equal volume. The single Body sliced into 32 layers with
155,362 deposited segments. The offline machine followed all 158,948
commanded endpoints including travel within 0.000001 mm of the nozzle
position relative to the bed. The test verifies coordinate transforms.
It does not measure mechanical accuracy or check hardware collisions.

Print a labelled calibration coupon before choosing limits. Include the
radial series, vertical gaps in whole layers, a captive hinge and finally
a centred pair of gears. Measure both the finished dimensions and whether
the parts move freely after cooling. Repeat for each process profile.
[Prusa's modelling guidance](https://help.prusa3d.com/article/modeling-with-3d-printing-in-mind_164135)
suggests 0.3 mm as a starting point for moving parts. That is neither a
universal process limit nor a tooth backlash specification.
