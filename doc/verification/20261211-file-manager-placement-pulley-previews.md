# File Manager, placement values, V-pulleys and intermediate Assembly previews

## Scope and implementation

This follow-up preserves the drawing and explicit-regeneration changes recorded
in [the earlier verification](20261211-drawing-navigation-precision-save.md).
No native schema, shared placement equations, or dependency-regeneration policy
changes are introduced here.

- File Manager shows one current-folder path and an expanded, named folder root
  below its library shortcuts. The folder retains the existing logo/text metadata
  presentation. Up moves to the immediate parent. The right side of the Tree
  toolbar sets the current folder as the working directory. Copy and Move use
  that working directory directly, with collision and recursive-target guards.
  The file context menu adds its extension to the current directory's hide filter.
- An impossible numeric placement-reference edit restores the preceding exact
  value, side, references and frame. The owning dialog's ordinary solve supplies
  success/failure; successful edits do not add a solve. Already unresolved drafts
  remain editable. This scoped shared-placement UI change was explicitly approved.
- New V-pulleys put the first groove at axial zero and subsequent grooves at the
  catalogue spacing. Previously saved pulleys retain their original axial datum.
  The shared icon has a truncated V cross-section. Explode all converts the native
  meridian to an ordinary editable Revolution in one transaction, retaining its
  feature, Sketch and point identities and exact world geometry.
- Sweep/Loft intermediate previews apply the occurrence transform once. New Loft
  owned-profile editing reuses its guarded Assembly input and publishes only
  private wire, annotation and native reference packets. The existing full scene
  path remains the fallback when the source/occurrence/generation guard expires.
  Native datum planes and exact sibling curves use the command-reference tail;
  material buffers and their selection index are not rebuilt for these edits.

## Windows verification

Tests used Qt 6.11.0 / OCCT 8.0.1 and actual Qt widgets/events on an isolated Windows
desktop. Main GUI executable SHA-256:
`c32de4b3c77e674305656632e2f309aba94afa39afb6051054475298e31e0ac4`.
The local evidence directories below are under `build/verification/` and are not
release assets. Each GUI result records executable hash, flags and elapsed time.

| Check | Evidence | Result |
| --- | --- | --- |
| Folder navigation, Tree branding, working-directory action, extension filters | `file-controls-layout-final-1211` | PASS, 8.989 s |
| Direct copy/move, collisions, same/recursive destinations | `file-transfers-layout-final-1211` | PASS, 1.883 s |
| Main-window file editing/opening, tab behavior and close/save choices | `file-manager-workspace-final-1211` | PASS, 11.675 s |
| New documents from configured start templates, active context and normal commands, five languages | `new-document-workspace-final-1211` | PASS, 50.222 s |
| Invalid/valid placement edits on both branches, repeated edits, exact restoration, preview counts, read-only and unresolved cases | `placement-recovery-final-1211` | PASS, 2.796 s |
| Pulley geometry, all four catalogue sections and placement branches | `pulley-geometry-final-1211.log` | PASS, 216 cases; 10,000 preparation iterations in 17.67 ms |
| Pulley native modeling, editable exploded meridian, downstream cut, persistence and Undo/Redo | `pulley-native-final-1211.log` | PASS, 32 top-level cases, 14.689 s |
| Pulley GUI, context explosion, real point drags, five languages, nested active Part | `pulley-workspace-explode-camera-1211` | PASS, 39.638 s |
| Datum Plane/Point/Curve command reference packets, rotations, nested occurrence paths and zoom | `command-reference-native-planes-1211` | PASS, 36 comparisons, 2.487 s |
| Editing Sketch layer versus ordinary full publication, exact native contexts and picking | `editing-sketch-owned-final-1211` | PASS, 960 comparisons, 113.765 s |
| 2D Sweep, H Curve, H Sweep and Loft intermediate drafts in an active Assembly Part | `progressive-previews-final-1211` | PASS, 68.593 s |
| Standalone Loft Properties, owned sketches and confirmation lifecycle | `loft-standalone-final-1211` | PASS, 34.085 s |
| Standalone guide-network surface and owned editors | `general-surface-standalone-final-1211` | PASS, 13.609 s |

The native exploded-meridian matrix covers Distance/X/Y/Angle on three applicable
edge orientations, both selection orders, driving/reference and locked states,
three successive value edits and three successive point drags. Equations are
checked independently; impossible reference/locked edits retain the model.
Fully fixed geometry cannot escape by dragging. Save/reopen, repeated regeneration,
source edits with a downstream cut, Undo and Redo are covered. The GUI additionally
enters the ordinary Revolution's owned Sketch, drags actual points and verifies
Cancel restoration. This does not claim exhaustive coverage of every Sketcher
constraint or every downstream consumer of pulley-specific pitch centerlines.

The 960 display comparisons cover four context combinations, passive annotations,
reopening, locked/driving states, five display modes and three dimension values.
Framebuffer output, exact reference geometry and offered selection identities are
checked. For the new exact-native context, duplicate display/reference candidates
are collapsed only by identical authored identity, preserving first-offer order;
the other contexts retain the previous raw comparison. Native source geometry is
unchanged and clearing/invalidation removes the private tail.

## Measured preview cost

The complete four-command GUI run used the existing POKUS Assembly fixture.
Returning from a completed intermediate Sketch took 177–336 ms. Loft's two
returns were 238 and 227 ms; its Sketch entries were 929 and 1,045 ms. These are
end-to-end harness measurements including event processing. All measured
transitions had zero full-scene publications, material GPU uploads, adjacency
builds, surface-batch builds and appearance builds. The test also checks unchanged
material vertices/triangles/face references, exact transformed draft references,
rendered intermediate wires in three modes, repeated editing and Cancel, and no
OCCT calculation or source-document mutation.

A focused same-fixture Loft comparison measured Sketch return from 5.320 s before
the retained-input fix to 0.196 s afterward (entry 7.620 s to 1.140 s). This is an
observed fixture result, not a universal latency guarantee. Changing actual source
inputs still invalidates reuse. The tests do not suppress required source refreshes.

## Localization and limits

All new UI labels, tooltips and placement validation text are present in Czech,
English, German, French and Russian. Catalog/coverage validation passed with 5,600
translation calls and 6,057 keys (`followup-localization-final-1211.json`). Actual
language switching is covered in the File Manager, start-template, placement and
pulley tests. The viewer changes introduce no user-visible strings.

Linux was not executed on this Windows host. The implementation is shared C++;
no alternate platform modeling or display algorithm was added. These results do
not substitute for the separate committed-source Windows package, signature,
factory-library and release acceptance gates.

## Local development deployment

The tested GUI above was copied to the output selected by the unchanged root
`zima-cad.bat`: `build/cpp-windows-release/command-audit-runtime/zima-cad-cpp.exe`.
Its dependency DLLs were verified byte-identical to the tested runtime. Personal
configuration and native models were not replaced during deployment. A subsequent
File Manager workspace GUI check passed in 12.002 s from that installed path,
recorded in `build/verification/deployed-gui-smoke-1211/results.json`.
This is a local development update, not acceptance of a public Windows package.
