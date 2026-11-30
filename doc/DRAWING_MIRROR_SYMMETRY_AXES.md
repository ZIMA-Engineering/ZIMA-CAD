# Mirror symmetry axes in Drawing Show/Erase

## Requested scope

Requested and confirmed by the user on 2026-11-30. Implement in the next
version after Windows 2026113005; do not delay or rebuild 2026113005 for this
feature. Status: queued, not implemented.

- Offer a Mirror feature's symmetry axis in Drawing views through the existing
  Show/Erase workflow, using ordinary centerline presentation and axis controls.
- Derive the annotation from the exact 3D mirror plane. Retain the plane as
  the 3D modeling definition; do not create an arbitrary independent model axis.
- Associate the annotation with the owning Mirror and the exact source document
  and occurrence. Changes to the mirror plane must update the Drawing annotation.
- Offer the axis in orthographic views where the mirror plane is edge-on and
  therefore projects to a line. An oblique or face-on plane does not generally
  define a unique 2D symmetry axis. Do not fabricate one from an arbitrary plane
  intersection. The user confirmed that this is a Drawing-view annotation.
- Preserve Show/Erase visibility and normal axis presentation through Drawing
  refresh, view orientation changes, save/reopen and Undo/Redo. Handle unavailable
  sources without silently attaching to a different Mirror.

## Initial code trace

The existing `ModelAnnotationKind::Axis` and Show/Erase axis filter provide
the shared presentation path. `ModelAnnotationSource` supplies exact axes,
reference identities and annotation frames. Mirror handling currently found in
`cpp/modules/workspace/src/drawing_annotation_sources.cpp` transforms copied
annotation sources; it does not establish the requested symmetry annotation.

Trace both Part and Assembly Mirror ownership before implementation. Reuse
existing projection, finite axis extent, picking and vector-output conventions.
For a normalized mirror normal n and viewing direction d, edge-on eligibility
depends on n dot d being zero within an explicit angular tolerance. Test both
normal signs, translated/rotated planes and transformed occurrences. Use exact
authored plane geometry, not display tessellation.

Review whether existing persisted annotation fields fully express the source
contract. If a native format or required persisted contract must change, obtain
the scope approval required by AGENTS.md before editing it. Include all five
UI languages and native plus actual Show/Erase GUI verification.

This item accompanies the agreed
[post-release stabilization round](verification/20261130-stabilization-plan.md).
