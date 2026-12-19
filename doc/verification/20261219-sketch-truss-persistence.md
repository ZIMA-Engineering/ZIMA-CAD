# Sketch truss input persistence, 2026-12-19

## Native contract

Part envelope 63 with payload 86 and Assembly envelope 51 with payload 65
store one optional sketch truss. The explicit conversion chains from ZIMA-CAD
9 initialize it as absent. Opening an older file does not write it. Save or
Save As writes the current format. Drawing format is unchanged.

A joint records the sorted set of incident sketch segment identities, including
the authored point ID for endpoints and the occurrence and source document
for external Parts. A section refers to its source segment and two joint
bindings. These identities survive traversal reordering and rigid translation.
Topology loss blocks automatic rebinding. Cancel retains the last confirmed
inputs. Rebuilding the selection allows an explicit replacement.

OK commits input only. Sketch references, crossing policy, restraint flags,
forces, symbol visibility, area and E survive a round trip. Calculated coordinates,
stiffness, displacements, reactions and member forces remain transient. Analysis
metadata is independent of the Part solid calculation cache.

## Windows verification

- The [Warren example](../../examples/fem/README.md) runs in a Part, an Assembly
  with native sketches and an Assembly referencing a Part occurrence. Checks
  include equilibrium, member forces, native readback, session Undo/Redo,
  stale commits, invalid indices and sections, missing references, unchanged
  OK, Cancel and changed OK. No Body calculation was invoked.
- The spatial test uses a three-legged tripod. Each foot is 1,000 mm from the
  centre, with a 1,000 mm rise. Summing direction dyads gives diagonal free
  stiffness (0.75, 0.75, 1.5) times EA/L. Tests check all three displacements
  and resultant forces, plus equal reactions under a purely vertical load.
- Native Windows Qt captures use the checked-in example and all seven catalogs.
  The new-document GUI check covers the first editable context for the Part
  and Assembly templates. Sheet FORM insertion and its dependent checks passed.
- The native refresh tool regenerated and reopened 4,000 tracked inputs,
  including eight templates. Factory sources came from Git. Six locally edited
  Parts were left untouched. The staging check compared every Git blob with
  the verified output allowing only Git text line-ending normalization.
- The Assembly contract test uses the same 8 MiB Windows stack reservation as
  the truss storage test. Its previous default stack overflowed with the
  expanded native fixtures. The rerun passed. Linux verification is pending.
