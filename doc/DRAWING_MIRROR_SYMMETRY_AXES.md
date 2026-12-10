# Mirror symmetry axes in Drawing Show/Erase

## Requested scope

Requested and confirmed by the user on 2026-11-30. Implement in the next
version after Windows 2026113005; do not delay or rebuild 2026113005 for this
feature. Implemented in the post-release stabilization work; verification is
recorded in [the stabilization results](verification/20261130-stabilization-results.md).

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

## Implementation

The existing `ModelAnnotationKind::Axis` and Show/Erase axis filter provide
the shared presentation path. `ModelAnnotationSource` supplies exact axes,
reference identities and annotation frames. `drawing_annotation_sources.cpp`
now also supplies transient exact symmetry planes for in-Body Mirrors,
whole-Body Mirrors and Assembly-owned component Mirrors. Pattern operations do
not contribute a symmetry plane.

Part-local planes follow their owning Body frame. Whole-Body and component-copy
planes already belong to their owning document frame. The existing occurrence
transformation chain carries these planes through nested, mirrored and patterned
Assembly occurrences, retaining the actual owner document and exact instance path.
The semantic identity is `mirror:symmetry` on the owning Mirror.

For unit plane normal n and view depth d, eligibility is `abs(dot(n,d)) <= 1e-8`.
The projected line passes through a point on the exact plane and has direction
`cross(n,d)`. Its sign is canonical in the view. The shared axis path provides
finite extent, centerline strokes, picking and printing. A face-on or oblique
plane produces no usable symmetry axis. Previously shown annotations retain
their presentation as unresolved until the same source becomes eligible again.

The view stores its ordinary Axis snapshot using the existing source identity,
model-axis endpoints and presentation fields. Source planes are transient;
there is no new native-format field, required sidecar or shared-placement change.
The five catalogs name the entry as a Mirror symmetry axis.

This item accompanies the agreed
[post-release stabilization round](verification/20261130-stabilization-plan.md).
