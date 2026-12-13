# Assembly FEM selection and calculation scope

The user authorized Assembly FEM, its native `.asmz` extension and a verified
Windows release on 2026-12-12. The implementation uses the existing shared C++
FEM solver, exact native geometry, reference-entry controls and properties
windows. It does not change the protected shared placement solver.

## Sources and ownership

A study belongs to its Assembly. It selects a whole Part occurrence or individual
resulting material Bodies. Whole-Part selection includes hidden, unsuppressed
resulting Bodies. Consumed Boolean inputs are not additional material. Selections
retain the full occurrence path, source document ID and optional Body ID, so
repeated and nested occurrences remain distinct.

All Bodies inherit material from their source Part. A multibody Part remains one
placed Assembly component. Its placement may reference either Body, and moving
that component moves all its Bodies together. Placement does not establish a
mechanical connection. A Boolean result may contain disconnected solids; one
Body identifier does not establish connectivity between those solids.

Conditions retain explicit target Bodies and exact reference identities.
Measurement points require one owning Body, including at a shared interface.
Part-based FEM retains its existing ownership rules; Assembly reference paths
are accepted only by the explicit Assembly adapter.

## Mechanical calculation

The implemented Assembly analysis is linear static mechanics with T4 or T10
meshes and material assignment per tetrahedron. Independent solids have separate
degrees of freedom. Only an explicit bonded pair joins nodes at a common surface;
point/edge contact or coincident placement alone cannot transfer forces. Private
Gmsh fragmentation retains original-solid ownership and rejects ambiguous volume
overlap. Internal pressure references retain the selected material side.

Source inspection uses published calculated snapshots without CAD regeneration.
Explicit calculation resolves authoritative open, unsaved Parts, or validates
closed source snapshots/files. Material changes invalidate the solution while
retaining reusable geometry/mesh. Geometry, placement, study and condition changes
invalidate the dependent calculation. Source generations, including closed-file
stamps, guard acknowledgement of unresolved conditions. A first failed OK keeps
pending edits private; a second unchanged OK may save an unresolved definition.

The GUI supports whole-Part/Body selection in View and Tree, independent wire
inspection, condition targets and explicit bonds through shared reference cells.
Creation and later editing share the same internal properties dialog. Unchanged
OK creates no Undo transaction. Nested results retain the active occurrence frame
and leave the top-level passive Assembly context visible.

## Persistence and compatibility

Assembly outer version 44 / payload 58 adds `fem_studies`. Published version-9
outer 42 / payload 56 loads through explicit validated initialization of an empty
study list. Opening never rewrites sources; explicit Save writes the new version.
Part and Drawing formats are unchanged. Both millimetre and inch Assembly start
templates were converted with the changed native implementation and exercised
through New Document in all five languages.

The factory native inventory and protected project were reviewed. Protected
originals remain untouched; verified copies and conversion checks are recorded in
the [integration verification](../verification/20261213-assembly-fem-integration.md).
All required study definitions live in `.asmz`; calculation caches are disposable.

## Current limits

This scope does not add nonlinear/frictional contact, dynamic Assembly analysis
or Assembly thermal analysis. Assembly-owned cut and derived Mirror/Pattern
outputs currently lack the required authored per-Body result mapping. They are
unavailable as FEM sources and are rejected rather than substituted with an
uncut source Part. Supporting them requires extending that result ownership
contract. Ordinary Part Boolean outputs are supported.

See the [meshing foundation](../verification/20261213-assembly-fem-meshing.md) and
[integration verification](../verification/20261213-assembly-fem-integration.md)
for finite coverage and platform limitations. The small analytical fixtures are
correctness checks, not performance promises for large production assemblies.
