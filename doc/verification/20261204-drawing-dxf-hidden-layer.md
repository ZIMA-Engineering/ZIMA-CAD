# Drawing DXF hidden-edge layers

## Scope and cause

The Drawing DXF paint device previously wrote every entity to layer `0`.
Hidden-edge pens already produced dashed output, but could not be separated
from visible geometry by layer. Pen style alone cannot identify hidden edges:
section hatches can also be dashed, and gray hidden-edge display uses a solid
pen.

The sheet renderer now passes the actual projected edge's hidden flag to the
DXF device only while painting that edge. DXF hidden lines use the declared
`HIDDEN` layer and the `DASHED` linetype, including when gray hidden-edge display
is selected. Visible geometry and annotations retain layer `0` and their
existing styles. Clipped fragments inherit their source edge's classification.
PDF, interactive rendering, geometry, native persistence and reference identity
are unchanged by this output-only metadata hook.

## Verification

The Drawing DXF command regression checks layer membership, the layer table,
linetypes, thin hidden lineweights, normal and gray hidden-edge display,
circular clipping, dashed visible hatches and text. Existing checks cover paper
coordinates, unit invariance, native reopening, PDF annotation values and
transactional export errors. The current-code native test passed on Windows in
0.464 seconds, including all four style/crop combinations and the existing
unit, annotation, source-ownership and atomic-error checks. Evidence is in
`build/release-0401/retry-dxf.log`, `.stdout` and `.stderr`.

The new fixture first needed its required native source identity. Its initial
endpoint assertion also incorrectly required exact analytic circle intersection
from the existing flattened Qt paint-device clip. The corrected assertion uses
the established 0.01 mm paper-output tolerance and measures 0.00558014 mm in
both cropped cases. This change does not alter clipping or native geometry;
the result is not claimed to be an exact analytic DXF crop intersection.
The complete release gate reruns this test from the final committed source.

Localization review: no user-visible UI text is added. `HIDDEN` is a stable DXF
layer identifier; all five UI catalogs are unchanged. The shared implementation
is used on both platforms; this release's execution evidence is Windows only.

## Existing local binary orientation check

The prior normal executable, SHA-256
`f839acd1df166a28deb22f07bd76d5d86e154814fc68e0c53d2d51702564e851`,
created an isolated native Drawing with Top camera horizontal `(1,0,0)`,
vertical `(0,1,0)` and depth `(0,0,1)`. It therefore contains the corrected
right-handed Top camera, unlike the reproduced pre-fix baseline. The broader
isolated GUI verifier then stopped at its localized-settings check; this is not
claimed as a complete GUI pass. The seven-view, derived-view and export matrix
is documented in `20261202-drawing-handedness.md` and reruns as a release gate.
