# Occurrence positions, source preview and spatial programs

Windows Release verification on 2026-12-16. See the [placement and motion workflow](../development/20261216-mechanism-program.md).
The code is shared across Windows and Linux. Linux was not built or run here.

## Storage and dependencies

The Assembly envelope is version 50 and its payload is version 64. Both
inch and millimetre start templates were updated. Older readers cannot
open newly saved Assemblies. Loading a v63 position expands its mate
values against matching original rows by ID and kind. An unmatched legacy
definition stays unresolved. Each new position owns its own reference
rows, including supports, types, flips and limits. A stable position ID
survives renaming. Family cells and program destinations use identities.

The read and round-trip check passed on 119 Assembly inputs, including
111 factory library Assemblies, both start templates, the v9 fixture,
three cam examples and two protected ZE0176 Toyota copies. SHA-256 checks
for both backed-up Toyota Assemblies and both source Parts matched the
backup inventory after testing. No bulk rewrite of user files or library
models was performed. The Toyota results refer to the available backup
copies. They do not certify another project revision.

## Native checks

Six selected CTest cases passed in 36.22 s. They covered Assembly storage
and contracts, Family Table, spatial motion, spatial poses and translations.
The Family tests cover different support planes, position selection,
variant-local references and legacy positions. The motion fixture checked
the serialized Program, Undo and Redo, a nominal speed, elapsed time,
dwell, reverse travel along a 3D Curve and a two-piece Sketch, coordinated
joints, a named target, a rotated local offset, an exact pass, a bounded
line blend and a rejected blend into a curve. An unreachable visit and a
missing target retain a valid state. The motion test checked that the
serialized construction and solid calculation count stayed unchanged.
Five additional component command suites passed in 2.65 s. They covered
component activation, sources, removal, properties and general commands.

## User interface

- Five GUI contracts passed in 53.36 s on an isolated Windows desktop.
  They covered figures, component properties, Family Table, position tabs
  and spatial programs, and the roller cam. The position test invokes the
  View inspection display path, selects a saved position, cancels and adds
  a position column. It exercises the menu directly after setting the
  inspected path. It does not synthesize a physical assembly double-click.
  Program playback reached the named slider target, paused, resumed,
  completed and reset without changing the construction revision.
- The replacement test checked the preview source identity and View mesh
  publication before OK, then verified cancellation against the serialized
  Assembly. A separate picker run passed insertion, activation, explicit
  open, browser cancellation, Properties cancellation, OK, Undo and Redo.
- The Part figure test ran on separate writable copies of Boy-1360 and
  Man-1800. It clicked the left hand grip in the View, selected the eye
  camera, sent middle-button motion, checked Escape rollback, repeated
  the drag and checked release. Camera return preserved the original
  camera and reused the mesh. The tests also exercised resetting, saving,
  reopening and Undo/Redo. The separate figure workspace test covered
  the four library rigs.
- The position and Program dialogs were exercised in cs, en, de, fr, ru,
  it and pl. All seven Qt catalogs passed coverage for the changed literal
  translation calls. Each contains the 33 new keys with matching parameters.
- The development launcher `zima-cad.bat` started the rebuilt executable
  with the isolated position and Program verification enabled. The test
  created its Assembly fixture and exited with code zero.

## Boundaries

Programs use spatial kinematics. Speed determines nominal segment duration.
Blending requires consecutive lines and the final visit must stop. No robot
controller, dynamics, collision clearance or minimum-travel guarantee is
implied. The fixture checks above do not substitute for testing the full
presentation Assembly.

The separate `zima_cpp_invalid_dependent_fillet_ui_contract` failed with
the same missing-edge repair assertion on the previous Windows executable
and the updated one. It is outside this change. The targeted checks above
are not a successful full-suite run.
