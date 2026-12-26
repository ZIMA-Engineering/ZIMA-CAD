# Part stock measurements and PS2PDF replacement

Windows development verification on 26 December 2026. This change follows the
frozen 2026122601 release source. It changes no file schema, factory template,
container placement or assembly occurrence rule.

## Part Relations

The read-only inputs `model.box_x`, `model.box_y`, `model.box_z` and
`model.stock_length` are lengths in the Part's selected units. The Part
measurements menu inserts these names at the caret. As with mass, calculated
values feed output parameters. They cannot drive geometry. OK stores the
program. Regeneration or Save publishes its physical outputs. Measurement
reads the calculated BRep only when a corresponding expression is present.
It does not replay history or inspect display triangles.

The box is aligned with the Part axes. For a single stock Body the longitudinal
measurement uses the Body-local solid before rigid placement. Straight members
are projected onto the normal of their first material extrusion. A circular
member uses the distance from the centre of its catalogue section envelope
to the authored revolution axis. With plain radial ends the developed length
is this radius times the sum of the actual side angles in radians.

For trimmed circular members a limiting radial plane through the bend axis
supports the finished solid. The signed maximum projection onto its normal
crosses zero at the extreme angle. A bracketed solve on each side uses a
linear tolerance of 0.0000001 mm. For sweeps over 180 degrees each side is
isolated at the middle plane before the search. This prevents a second
intersection with the remote side. The two limiting angles include the
true ends of the mitres and exclude the temporary machining extension.
The value describes geometric development. Material stretch, tooling and
process allowances require an explicit correction such as
`L = model.stock_length + 5` in a millimetre Part.

This stock convention targets the catalogue extrusion and circular frame
revolution with a sketch axis. Arbitrary sweep paths, unrelated multiple
Bodies and external rotation axes do not define a common stock length.
Missing measurements stay unavailable. Existing Parts retain their authored
formulas. Newly generated frame Parts use the measured length in the stock
designation. The two sheet templates have no length formula and remain
outside the linear catalogue check.

## PDF conversion

The folder command requires explicit consent for existing files. Switching
destination clears consent. Duplicate output names still block submission.
A direct file conversion asks before replacing an existing PDF. The converter
checks the reviewed path, size and timestamp, runs Ghostscript in a temporary
directory, checks its exit status and the PDF header, then commits through
QSaveFile with direct-write fallback disabled. New outputs use a no-replace
copy. Each file commits independently. Cancelling before submission writes
nothing. Failed conversion does not delete the previous PDF.

## Verification

- `zima_point_profile_tests --catalogue-stock` evaluated all 470 linear
  catalogue Parts and compared the measured length with L. All matched in
  29.2 seconds. This checks the stored representatives of family tables.
- Frame tests covered straight stock, rotated rounded rectangles, both
  directions of a mitred tube, 90 and 252 degree plain bends, a 270 degree
  bend with two mitres, a changed extrusion, millimetres and centimetres,
  an allowance, Save/reopen, Undo/Redo and unchanged confirmation. A radius
  of 1,000 mm and 90 degrees gives 1,570.796 mm at three decimals.
- The frame GUI verification passed including the curved model and shared
  occurrences. The measured explicit frame regeneration took 314 ms and
  unchanged regeneration took 79 ms on this run.
- File Manager tests exercised selection, conflicts, destination change,
  Cancel, changed targets, conversion failure and successful replacement
  with Ghostscript. A separate copy of a PostScript PLT converted successfully.
- The Relations editor, templates, Save properties, localization and File
  Manager controls tests passed. All seven languages have native dialog
  captures and local PDM preview captures. The generated guide check passed
  for 1,584 HTML pages and 52,000 local links.
- Linux was not built or run in this Windows session.

See the [File Manager guide](../guides/file-manager.md) and
[Part guide](../guides/feature.md).
