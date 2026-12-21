# Part profile unification and example verification

Ordinary Part extrusions and revolutions use the Modeling Feature editor.
The toolbar, old action aliases, Sketch transformation, importers and example
generators use the same authoring path. A historical ordinary profile opens
as a private Feature draft. Cancel and unchanged OK keep the source. Editing
and confirming upgrades the definition in the original history slot.
The original dimension number allocations also identify simple upgraded
profiles which still need the old operand topology to preserve references.

Sheet Cut retains its own sheet payload and subtraction behavior. The GUI
and command host share initialization of the cut flag, solid result and
subtractive operation. The sheet-specific limits and clearance survive.
Revolved sheets and existing Assembly cuts retain their specialized paths.
The Part, Assembly and Sketch storage formats are unchanged.

## Factory examples

The conversion covered 68 ordinary extrusions in 41 Parts, including
mechanism examples, command samples and four archived Assembly examples.
Independent copies were evaluated before and after the edit. The comparison
checked each history boundary for calculation errors, volume, area and
face and edge keys. Reopening checked the saved result and primary dimension
identity, followed by regeneration. Two older wing test fixtures were also
checked outside the distribution. Six additional example Parts at native
envelope version 58 were regenerated and read back with the existing
version 58 converter to keep the Fan, Spring and Command examples readable.

Run `python tools/verify-standard-profiles.py` to scan tracked factory Parts,
templates, sample models and the work-example archives. The scan inspects
the native history type and the sheet-specific discriminator. It complements
the geometry and persistence checks in `zima_unified_profile_tests`.
The Windows regression covers both directions, one-sided, symmetric and
two-sided extrusion and revolution, successive edits, Undo and Redo.
Sheet Cut, revolved sheet anchors, import, native example regeneration,
the Feature editor and the example browser were exercised on Windows.
Linux and macOS have not been verified.

## Material relations

The millimetre and inch Start Parts use `material = material.name`. The
designation stored as MATERIAL_NAME supplies the grade when the library
names the material by its grade. `material.condition` exposes CONDITION
independently. A missing condition resolves to empty text. The template
relation can be edited or removed. Manual parameters remain independent
in documents without such a relation. The metadata test covers assignment,
repeated assignment, missing condition, Undo, Redo and removal.
