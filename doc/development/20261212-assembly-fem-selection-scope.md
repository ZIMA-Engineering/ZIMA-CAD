# Assembly FEM selection scope — 2026-12-12

The user intends to continue with Assembly FEM after the current Windows release
and a PC restart. This note records agreed behavior, not an implemented coupled
Assembly solver.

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

Before implementation, trace the current FEM document/solver contracts and define
the required connection, source-update and result-ownership behavior. Any native
format or protected placement-contract change still needs the applicable explicit
scope agreement. No such format or solver change is made by this note.

Planned regression cases cover whole multibody Parts, individual Bodies, Boolean
outputs including disconnected regions, and repeated/nested occurrences of the
same source. Verify selection, load/support identity and result ownership in
each case, together with source edits, explicit regeneration, save/reopen and
Undo/Redo. These Assembly FEM cases remain to be implemented and executed.
