# Drawing camera handedness

## Report and reproduced baseline

The user reported mirrored model views on a Drawing and supplied a photograph
of an asymmetric bracket. This investigation takes priority over the unfinished
hypoid and large-assembly work. The baseline is the local working tree based on
`52263391c1de5ad5e8d45dbaa336a15265f1fd97`, Windows/MSVC, Qt 6.11.0.

`drawing_handedness_tests.cpp` reads the actual `MeshView` rotation after each
standard-view animation. Its independent fixture places an asymmetric L in
front of an opaque panel and a separate line behind it. These are transformed
from that actual model camera into world coordinates before Drawing projection.
It does not derive its expected orientation from the Drawing camera table.

The baseline failed all seven camera comparisons:

| View | Confirmed discrepancy |
| --- | --- |
| Front, Back | Horizontal/vertical agree; depth is reversed and the rear marker is visible. |
| Left, Right, Top | Horizontal direction is reversed. |
| Bottom | Vertical direction is reversed. |
| Isometric | Rotation differs from the established model camera, with reversed viewing depth. |

Disposable baseline evidence: `build/drawing-handedness-before.log` and
`build/verification/drawing-handedness/before/`.

## Cause and bounded repair

Drawing standard cameras and named-camera conversion constructed left-handed
frames with depth pointing into the screen. Workspace validation also required
that negative determinant. However, the existing vector occlusion, GPU depth
buffer and shaded output consistently treat larger depth as closer to the eye.
The camera producer and its validation therefore disagreed with the renderers.

The fix uses view-local X to screen-right, Y upward and depth towards the eye,
matching the actual 3D viewer. Standard views retain the model viewer's existing
orientations; named views use the same positive camera Z. Validation requires a
right-handed orthonormal frame. Existing depth renderers and geometry are not
changed. Derived views remain rigid quarter turns of the complete parent frame.

Sheet coordinates still grow from right to left. That convention positions the
view origin and anchors the frame/title block; local model-view X is added in
screen-right direction. No sheet, symbol, title-block or dimension coordinate
system is reversed by this change.

## Verification status

The seven actual viewer camera comparisons passed, with maximum basis error
below 1.5e-7 against the 2e-6 camera tolerance. Asymmetric front/back markers
passed in GPU, screen and print painting. All 112 derived camera cases, native
save/reopen and Undo/Redo passed. Twelve existing view, dimension, annotation and
export gates passed; the annotation-layout fixture was corrected to the new
right-handed convention and passed separately.

A disposable copy of `2060119-003_D.prtz` also passed the full run, generating
native model/sheet captures and PDF/DXF exports. The top view was visually checked
against the model and a Poppler rasterization of its PDF: the large left-hand
hole and the smaller right-hand features have the same orientation. Evidence is
under `build/verification/drawing-handedness/after/`; logs are
`build/drawing-handedness-native.log`, `build/drawing-handedness-regression.log`
and `build/drawing-handedness-annotation.log`. User source files were not edited.

Factory camera repair passed for all 137 nonempty library Drawings (279 changed
views, 783 manual dimensions and 7,373 model annotations). Five empty templates
need no camera repair. The authoring camera producers now use right-handed
frames while retaining their explicit paper-right/up vectors. The native staging
tool repairs root depth and rebuilds descendants, transports dimension layouts
and verifies the independently evaluated witnesses, dimension lines, labels,
values and identities. Twenty-three silhouette-side references were rebound
only after exact same-owner, same-occurrence line/circle geometry checks. No
unresolved dimension was retained or introduced. Native save/reopen and repeated
regeneration passed for every Drawing.

Eleven negative controls rejected altered dimensions, reference owners/sides,
layout evidence, styles, view positions, BOM data and model annotations.
Three saved samples were visually inspected after native rendering and PDF
export: ISO 4017, CSN 02 1111 (including a contour rebind) and DIN 74361 C
(including a section). Labels remain readable and their witnesses stay attached.
All 137 verified files were installed successfully; see
`build/factory-camera-install.log`. Evidence is in `build/verification/factory-camera-repair/`,
`build/factory-camera-layout-all.log` and
`build/factory-camera-negative-controls.log`. Installation checks all original
and repaired file hashes and retains verified originals under the staging tree.
This is explicit factory authoring, not a document-load compatibility branch.

No new user-facing text is introduced; localization review covers all five
catalogues by that absence. Linux execution remains unverified.

## Existing saved drawings

The file schema and extension are unchanged. Existing explicit camera snapshots
remain explicit snapshots: opening a document must not silently rewrite custom
views or their annotations. Views authored with the faulty camera must have
their standard or named orientation selected again, which also updates their
derived views through the existing edit path. The current patch does not claim
that merely reopening an old Drawing repairs its stored camera.
