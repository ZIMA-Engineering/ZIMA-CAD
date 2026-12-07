# Assembly annotation frames during command retirement

## Cause and scope

The final Windows GUI release check found that opening Construction Properties
from the reference-repair guide and cancelling it changed the scene packet.
The native document and calculation counter were unchanged. A full publication
contained the authored construction frames, but the retained annotation layer
discarded them. This affected unresolved constructions as well as nested
annotation composition.

The annotation packet now carries its authored object frames. The View replaces
only that small set, retaining displaced material frames for restoration when
the layer is replaced or removed. Assembly annotation generation uses the same
native frame/envelope helper as the full scene. Nested composition preserves
the object frames and excludes aggregate occurrence/document envelopes: a small
annotation packet cannot replace the bounds of a complete material component.
Separating an existing annotation layer also separates its frame keys.

This changes derived presentation metadata only. It adds no native format,
placement-solving rule, geometric approximation or implicit regeneration.
Localization review: no user-visible strings changed.

## Verification

- The actual reference-repair GUI verifier passes with local GUI SHA-256
  `561c90e356ab1bc9c9cc45e2be3dfde7413641e1caa7a1b9e0df53286cc13b51`
  in 4.11 s. It covers Part/Assembly repair, exact active nested occurrence,
  Skip, middle-button confirmation, Cancel, ordinary Properties, native reopen,
  Undo/Redo, changed editing context and explicit regeneration.
- The verifier compares every point/axis field by persistent identity because
  full publication and retained annotation publication legitimately use
  different temporary vector ordering. It still compares all coordinates,
  frame metadata, native document state and calculation counts exactly.
- The scene annotation GUI contract passes in 2.03 s: three display modes,
  three successive radius edits, identical framebuffer and candidate choices,
  private editor retirement, frame replacement/removal, restoration of an
  overlapping material frame, unchanged base publication and reference builds.
- Eight native valid/unresolved Point/Axis cases cover four rotations, native
  save/reopen, position/orientation edits and removal. Layered frames equal
  the full native scene exactly; publishing them does not rebuild material or
  its references.
- The existing repeated, rotated three-level annotation cache matrix passes
  with additional comparisons against the native full scene after edits and
  Undo/Redo. Object identity, origin, axes and validity are exact. Envelopes
  use an explicit `1e-8 mm` tolerance for floating-point bound accumulation
  through the alternative publication orders; exact source reference geometry
  remains covered by the existing independent reference comparisons.

## Complete local GUI coverage

All 22 pre-package GUI cases pass with the corrected production implementation.
The first eight cases use the GUI digest above. The remaining cases use GUI
SHA-256 `fd97f2b53b3c1e6ecdb9fa85cf353473a863fa0e36da3fffb882a329129ecb05`,
whose only subsequent change is the Sweep framebuffer verifier described below.
Coverage includes factory creation in mm/in and five languages, nested activation,
reference repair, Skeleton limits, native point termination, Sketch roles, Sweep
profile frames, reference retirement, template editing, ordinary selection,
selection filters, Assembly visibility, symbols, linked/owned Sketches, rotation
axes, external placement, textures, component sources and coordinate incidence.
The final signed package must still repeat all 22 cases against one exact binary.

The Sweep framebuffer verifier previously looked only for white pixels. This
failed on the correct dark curve in the local light theme, while the existing
dark-theme signed binary passed. Both framebuffer images were inspected. The
verifier now uses the View's actual foreground color and checks both themes,
restoring the original palette afterward. Each theme matches 80/80 positions
on the exact authored circle and zero positions on an outside control circle;
the existing native equations, repeated edits, contacts and reentry checks pass.
No Sketcher product behavior changes. A private packaging harness also had a
stale completion string for the reference-retirement verifier; its native run
already passed, and the corrected harness confirms the current exact marker.

Evidence: `build/release-0701/prepackage-frames-gui.json`,
`sweep-frame-theme-v1.json` and `prepackage-frames-remaining-v2.json` in the same
directory. Both annotation-frame contracts are now included in the replacement
candidate's mandatory 31 additional release gates.

## Representative Assembly operation

The actual GUI workflow on the isolated 309-source Assembly passes in 96.60 s,
including Sketch creation, reference confirmation, Undo/Redo, changed/unchanged
Save and native reopen. All 309 source document digests remain unchanged. No
build or compression job ran concurrently. The GUI digest is `fd97f2b5...` above.
The following are complete measured action times, including dispatched events:

| Action | Time |
| --- | ---: |
| Open feature Sketch Properties | 0.804 s |
| First reference hover | 0.149 s |
| Confirm placement reference | 0.168 s |
| Commit referenced Sketch | 0.661 s |
| Undo / Redo | 0.476 / 0.602 s |
| Changed Save | 2.440 s |
| Unchanged Save | 0.206 s |
| Native reopen | 30.350 s |

Both saves perform zero history evaluations, material publications, GPU uploads,
source refreshes and reference-index builds. Reopen performs zero history
evaluations and one material publication/upload. The new result is comparable
to the previous 2.303 s changed Save / 28.898 s reopen; one run does not establish
a statistically significant performance change. The frame correction introduces
no deliberate accuracy or behavior tradeoff. Evidence:
`build/verification/annotation-frames-assembly-v1.json` and the adjacent log.

Replacement signed package acceptance is still pending. These local checks do
not establish Linux GUI acceptance or completion of the Windows release.
