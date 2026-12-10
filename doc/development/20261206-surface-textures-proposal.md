# Surface textures in Appearance

Status: the user explicitly approved the Part format change for textures on
2026-12-06. Native storage, Appearance controls and GPU/CPU rendering are
implemented. Native, repeated nested-Assembly GUI and refreshed-template creation
checks pass on Windows. Large-Assembly release verification remains outstanding.

The user requested wood and OSB patterns on model faces and suggested a Textures
category inside Colors. Keep that category in the existing Appearance dialog;
reuse whole-Body and selected-face appearance assignment. Physical material
selection remains independent from visual appearance.

## Starting implementation

Before this change, `kernel::SurfaceStyle` stored color, roughness and metallic only.
`document_core/src/appearance.cpp` and `command_host/src/appearance_commands.cpp`
serialize those values. The native viewer supports embedded image decals for
wrapped artwork, but that is not a repeating, shaded surface-finish implementation.
The CPU renderer in `render/src/renderer.cpp` also only consumed uniform colors.
Adding a palette label alone therefore cannot implement this feature.

## Proposed first scope

- Textures category: spruce, oak, beech and OSB; preview swatches in the shared dialog.
- Texture size in model millimetres, in-plane rotation and optional translation.
  Fiber orientation is independent of the physical material definition.
- Face and Body assignments retain existing appearance target identities and
  precedence. A local mapping frame follows each repeated Part occurrence.
- Explicit XY, XZ or YZ planar projection in Part millimetres. This also projects
  onto curved faces; it does not unwrap them. State that behavior in the plane
  control tooltip. Do not infer new axes on regeneration. This first scope does
  not introduce cylindrical UV unwrapping or physical end-grain simulation.
- Embed each used image once, identified by its content digest, inside the native
  document. A palette may source a library image, but an assigned appearance must
  not depend on an external image path to reopen correctly.
- GPU texture uploads and mipmaps are shared by content digest. Appearance edits
  update mapping/style data only; no OCCT call, remeshing or scene reconstruction.
  Geometry, picking and authored wire highlights remain unchanged.
- The CPU renderer uses the same UV/repeat equations as the viewer. Existing
  technical Drawings use their established neutral shaded fill; retain that
  behavior as well as vector strokes. Textured technical Drawing fills would
  require a separate Drawing data/presentation change, outside this Part scope.

## Current storage and execution design

An optional `SurfaceTexture` stores image identity, two repeat sizes in mm,
two offsets, rotation, projection plane and a local affine mapping frame.
The Appearance image table embeds each used RGB8 sRGB image once as compressed
zlib/base64 data. SHA-256 covers dimensions, channel convention and raw pixels.
Limits are 2048 pixels per edge, 64 unique images and 128 MiB of decoded images
per image table. Assembly-owned overrides share one document image table across
all occurrences; inherited ordinary Part appearances remain in their native
source documents. Do not construct and immediately discard their image payloads
when saving an ordinary Assembly. Parts with no texture keep their existing appearance fields;
no alternate legacy loader or geometry sidecar is introduced. Start Part,
Skeleton and Assembly templates use this same current serializer.

Decoded images and their compressed bytes are immutable shared data. Readback
verifies dimensions, compressed payload, digest and references. In-process reuse
matches both digest and payload, avoiding repeated decompression of identical
verified data. Save reuses the encoded image. The factory PNG path is not a
required reference in an assigned native appearance.

Viewer batches prepare UV rows once when their real style inputs change.
The fragment shader samples repeating mipmapped textures; untextured, unlit and
scalar-field paths skip sampling. One GPU image per digest is retained in each
View while used. Camera movement and style scale/rotation changes reuse it.
Assembly presentation composes the inverse persisted occurrence placement with
the authored mapping frame. It never solves mates or regenerates geometry.

The CPU renderer caches the prepared mapping per distinct texture placement,
shares its image and samples with the same repeat/bilinear convention. Its
existing ray-traced lighting and tone mapping intentionally differ from the
interactive studio lighting; that is not a texture-coordinate difference.

## Required agreement and verification

This changes persisted Part appearance data. The user approved this change
separately from cross-Part placement. Include the factory/template inventory,
conversion where required and native verification under AGENTS.md.
Protect the Toyota production project and verify only isolated copies before any
separate authorization to replace originals.

Verify repeat scale, rotation, face identity after geometry edits, repeated and
nested occurrences, save/reopen without the image library, Undo/Redo, Cancel,
unchanged OK, five languages, Light/Dark, render/export equivalence and complete
interaction timings. Repeated hover/navigation must neither upload textures nor
calculate geometry. Sharing, resource budgets and invalidation need measured
large-Assembly coverage before release.

## Verification completed on Windows

Evidence is under `build/verification/textures-20261206`. The native texture
contract passed in 11.75 s, Appearance command contract in 0.47 s, software
render contract in 0.81 s, and five-language translation contract in 20.87 s.
These cover mapping equations for all projection planes, rotation and negative
coordinates, invalid image data, cold embedded-image readback without the image
library, shared images across 256 occurrence overrides, and unchanged geometry.

The actual main-window scene gate passed in 6.75 s. Four rotated occurrences in
nested Assemblies are compared against an independently composed mapping oracle.
Actual Appearance controls cover changed and unchanged OK, Cancel, Undo/Redo,
Light/Dark and resizing. Screenshots of the nested scene and both dialog themes
were visually reviewed. The gate exposed a disabled Undo action after an
appearance-only commit: the retained-scene close path now updates history action
availability without rebuilding geometry.

Measured interaction counts are zero OCCT calculations, one shared image upload,
zero GPU mesh uploads, and two scene publications from Undo/Redo. Appearance
opening samples were 818 ms first and 198–217 ms afterward on this small fixture.
Do not extrapolate these timings to the user's large Assembly. New texture UI
strings are localized in all five languages; authored palette names are not
translated user data. No new development binary has been installed from this work.

All six Part, Skeleton and Assembly start templates were rewritten and reopened
by the current native serializer. Their bytes are unchanged, as expected for
empty templates with no assigned optional textures. Actual GUI creation from
both millimetre and inch templates passes in all five languages, including the
initial editable context and normal command availability. The complete existing
Appearance regression suite also passes. Results and the template hash manifest
are in `templates-and-appearance.log` and `templates-refreshed.json`.

## Large Assembly and history verification, 2026-12-07

The current-format performance context contains 1,228,362 displayed triangles,
including the four independently checked textured occurrences. The first large
gate caught unnecessary material publication on Appearance Undo/Redo. Diagnostic
run `texture-large-profile-v1` measured 8.45/8.87 s in the scene stage alone.
The underlying history transaction took less than 0.1 ms and performed no OCCT
calculation; rebuilding unchanged display data was the bottleneck.

The ordinary in-Assembly Part Appearance command now records a proof for its
latest changed transaction: exact before/after revisions, all open source
generations, immutable calculated allocation, active document/occurrence/Body
and View publication. Only the matching native Undo/Redo pair can retain the
scene. A different edit, publication, source/context change or Family transaction
uses the ordinary refresh. Native history and dependency validation remain in
charge; no alternate Undo stack or persisted cache is introduced. Occurrence
appearance overrides and standalone Part history keep their established paths.

The small actual-window gate passes in 7.73 s, including three successive
Undo/Redo pairs and an intervening Body visibility change that must update all
repeated instances. Native Save/reopen retains the edited texture width.
Large gate `texture-large-v2` passes in 76.04 s with GUI SHA-256
`cd65375fa6006da2275621012fe833dcb6cc25c059c919e02f92be348d083cc2`.
Complete Undo/Redo samples, including event processing and rendering, are
739/737, 822/767 and 742/762 ms. Every appearance action retains the material
publication and GPU mesh buffer; geometry calculation count remains unchanged.
The native texture Save/reopen passes and all 309 passive-context source hashes
remain unchanged. The large fixture now prepares its wrapper from native
reference metadata without hydrating a redundant second copy of every source.

These are Windows local measurements. The earlier small-fixture statement of
two Undo/Redo scene publications is historical and superseded for the verified
in-Assembly Part case. A subsequent guard limits this optimization explicitly
to Assembly display; its rebuild and acceptance are recorded separately.
No new user-visible strings were added by the history optimization.
