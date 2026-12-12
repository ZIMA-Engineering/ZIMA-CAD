# Assembly FEM selection scope — 2026-12-12

The user requested continuing directly with Assembly FEM after the current
Windows release, without waiting for a PC restart, on 2026-12-12. This note
records agreed behavior, not an implemented coupled Assembly solver.
The user also authorized committing and pushing completed FEM changes to `main`
and publishing their verified Windows release on GitHub afterward.

- An analysis can select a complete Part occurrence or one particular material
  Body within that occurrence. Selecting the Part includes its resulting material
  Bodies; selecting one Body includes only that Body.
- Selection retains the complete occurrence path. Repeated insertions of the
  same source Part must remain distinguishable, including inside subassemblies.
- Material comes from the source Part and is common to its Bodies. This scope
  does not introduce independent material assignment for each Body.
- Keep authored Body/source-reference identity for loads, supports, meshing and
  explicit connections. Boolean outputs are selected through their current
  resulting geometry. One Boolean output can contain disconnected solid regions;
  do not infer physical connectivity from the existence of one CAD object.
- A multibody Part is inserted and positioned as one Assembly component. A
  placement reference may use a face of any displayed Body in that Part. Moving
  the occurrence applies to all of its Bodies together, preserving their relative
  placement in the Part. Assembly placement alone does not establish a physical
  connection transferring forces between disconnected Bodies.

The existing implementation retains per-Body outputs in the Part component
snapshot (`component_source.hpp`) and resolves placement through occurrence-aware
reference indexing (`reference_instance_index.inc`). Current FEM authoring chooses
a source within an active Part; the GUI verification includes displaying that
result in a nested Assembly occurrence (`fem_occurrence_ui_verification.inc`).
Those existing paths are inputs to the next design, not proof of coupled
Assembly-wide analysis, contact or connection support.

The user explicitly authorized changes to the native Assembly format for this
scope on 2026-12-12. Store the Assembly analysis, occurrence/Body selections,
conditions and explicit connections in `.asmz`. Preserve conversion from version
9 and all subsequent published formats, update both Assembly start templates,
and verify native save/reopen, Undo/Redo and GUI creation with active editing
context. Review affected factory Assemblies and protected project dependencies
on isolated copies; opening must not overwrite originals. This authorization
does not change the protected shared placement solver or the Part/Drawing
formats. No format or solver change is made by this note itself.

Before implementation, trace the current FEM document/solver contracts and define
the required connection, source-update and result-ownership behavior. The first
coupled analysis uses explicit mechanical connections; positioning or coincident
geometry alone must never silently bond independently authored Bodies.

Planned regression cases cover whole multibody Parts, individual Bodies, Boolean
outputs including disconnected regions, and repeated/nested occurrences of the
same source. Verify selection, load/support identity and result ownership in
each case, together with source edits, explicit regeneration, save/reopen and
Undo/Redo. These Assembly FEM cases remain to be implemented and executed.

## Implementation progress

The common linear-static solver now has a material-span entry point: either one
material for the complete mesh or one material per tetrahedron. Assembly callers
must resolve these from the source Parts. The existing scalar entry point uses
the same implementation. Focused native tests verify T4/T10 two-material axial
equations, stress and reaction balance, exact uniform-material equivalence, and
rejection of rigid motion in coincident but disconnected mesh regions. Existing
shaft, pressure and thermal numerical fixtures pass against the changed core.
This is solver preparation, not completed Assembly FEM functionality.
An optional per-face owning tetrahedron now preserves the selected material side
for pressure on a shared interface. T4/T10 tests load each side independently and
check displacement and stress against the axial solution; ambiguous or invalid
ownership is rejected. The ordinary exterior-face lookup remains the fallback.

The new standalone `FemStudy` definition retains the complete occurrence path,
source document and optional Body selection. Conditions carry explicit target
Bodies, including placed points without face references. Bonded connections name
two particular Bodies and are never inferred from occurrence placement. Native
JSON roundtrip tests cover repeated nested occurrences, whole-Part/Body overlap
rejection, condition ownership, duplicate bonds and atomic rejection of malformed
definitions. The type is not yet attached to `AssemblyDocument` or `.asmz`.

These focused checks use the accepted 1202 SDK/static dependencies and compile
the changed sources into a separate test directory. They do not modify release
1202. A complete current-source build, GUI integration, Assembly-format conversion
and end-to-end Assembly analysis are still required before acceptance.

## Meshing and remaining source lifecycle

The native meshing layer below is implemented and independently checked for
T4/T10, explicit bonds, material ownership and pressure direction. See the
[meshing verification](../verification/20261213-assembly-fem-meshing.md).
Occurrence/source resolution, the Assembly GUI and native study integration
remain incomplete; the standalone mesher is not a user-facing Assembly feature.

Reuse the exact native Body topology and the established Gmsh mesher. Prepare
private transformed occurrence snapshots on explicit calculation; preserve native
reference identity and the source Part's material. Repeated occurrences of the
same Part remain distinct domains. Hidden unsuppressed material is not implicitly
excluded. Missing, suppressed, replaced or stale sources must produce a repairable
diagnostic without substituting another occurrence or replaying mates on navigation.

For conforming bonded interfaces, fragment the private material volumes and
condition regions together, retaining Gmsh's input-to-output entity mapping.
Reject overlapping volumes with ambiguous ownership. Retain the identity of each
original solid region, including multiple solids in one Boolean result; a Body ID
alone does not justify merging their degrees of freedom. Duplicate common mesh
nodes across independent regions and merge only nodes on explicitly bonded
two-dimensional interfaces. Point/edge contact and mere geometric coincidence
must not transfer load. Validate every requested bond has a material interface.

Condition regions retain their selected Body domains when remapping nodes. Loads
on one side of an interface must use that domain's owning tetrahedron for the
outward pressure direction. Preserve source-domain ownership per tetrahedron for
material assignment, stress inspection and result selection. Verify partial
interfaces, T4/T10 conformity, disconnected solids, repeated/nested occurrences,
and independent exact equilibrium/displacement equations before GUI acceptance.
