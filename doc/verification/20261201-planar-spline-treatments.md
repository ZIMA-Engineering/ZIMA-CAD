# Planar spline Fillet and Chamfer verification

Date: 2026-12-01. Windows x64 Release, MSVC 18 toolchain, OCCT 8.0.1.
Baseline: `58e3882110ece21ecac8e76d095d77b0184c93d2` (documentation after
the immutable Windows 2026120101 release).

## Report and construction

The user's `HZRTJRJZW.prtz` contains a right extrusion, an OCCT R8 Fillet on
its top spline rim and an OCCT 8 mm equal-distance Chamfer on its bottom rim.
The report concerns one end of the treatments. The previous explicit ZIMA
builders rejected these individual curved spline rims.

The new shared construction follows the authored B-spline, using the planar
support normal as the fixed binormal. Its circular/triangular normal section
preserves the selected support sides through inflections. Endpoint tangent
extensions are trimmed by the real planar cap. The existing analytic prism
path remains responsible for straight splines with non-uniform parameter speed.
Solid generation remains an explicit calculation; inspection and previews reuse
the existing viewer data. Geometry code is shared between Windows and Linux.

No native schema, reference-entry or shared placement change was made. Existing
OCCT definitions retain their method. Start templates and factory documents
therefore require no conversion.

## Independent geometry matrix

`zima_cpp_planar_spline_treatment_tests` covers 46 cases:

- Polynomial and positive-weight rational cubic spline rims with inflections.
- Bottom/top rims, reversed edge orientation and a rigidly rotated/translated
  Body; repeated radii/distances of 2 and 3.5 mm.
- R Fillet, A x A, A x B, A plus 30 degrees and exchanged A/B supports.
- Automatic planar caps, explicit planar caps and perpendicular NoCut ends.
  Explicit and automatic cap results agree; NoCut has the expected different
  removal volume at the oblique endpoint.
- Nonempty generated-face ancestry, one positive-volume solid, material sense,
  BRep validity and exactly two face incidences at every nondegenerate edge.
- 25 exact curve-parameter stations and five cross-section positions per case,
  excluding only points outside the finite Body cap. Expected points come from
  independent normal-section equations, not sweep or display samples.
- Independent surface-normal checks at both interior Fillet contact curves.

Requested construction tolerance: `1e-7 mm`. Maximum measured section error:
`6.34615e-8 mm`; acceptance bound `2e-6 mm`, contact-normal cross product below
`2e-6`. The 46-case run took 13.917 s with other checks running; this is a
verification duration, not a speedup claim.

The first broad regression exposed the previously supported straight-spline
analytic-domain contract. The new curved constructor now leaves that path
untouched. An early rational-curve experiment also exposed non-manifold sheets
from reversing the section traversal with support enumeration. Canonical section
order and explicit final manifold checks resolve this without moving the
authored contact curves or increasing tolerances.

The final broader CTest run passed all three geometry targets, with no failures:

| Target | Duration |
| --- | ---: |
| Existing planar-edge Fillet regressions | 108.23 s |
| New 46-case planar-spline matrix | 12.76 s |
| Existing planar-edge Chamfer regressions | 236.14 s |

Evidence: `build/fillet-chamfer-20261201/regression-final.log`. Total sequential
CTest duration was 357.17 s. The final local GUI, CLI and affected test targets
also built successfully.

## User-model verification

All work used isolated copies under `build/fillet-chamfer-20261201/`.
Original SHA-256, unchanged after testing:
`b511ba532cf39f58d3fd80f5795d54dc66317f44b5b459e34362e9d5ad1bb97c`.

Both treatments were switched to ZIMA together. Sizes 6, 9 and 8 mm, all three
Chamfer modes, successive Undo/Redo, unchanged-set no-op, three regenerations,
native Save As, cold reopen, regenerate and STEP export passed. Semantic edge,
vertex, feature and Body identities survived. Save As intentionally assigns
the copied document its own document identity.

The document's authored linear tolerance is `0.001 mm`. An independent probe
read the exported STEP and tested 201 normal-section points per treatment:

| Treatment | Maximum distance to original OCCT result | Maximum distance to new ZIMA result |
| --- | ---: | ---: |
| R8 Fillet | 0.0748859 mm | 0.0000820332 mm |
| 8 mm Chamfer | 0.0937756 mm | 0.000245545 mm |

These are nearest-boundary distances at the checked points, not a global
Hausdorff bound or manufacturing certification. Both new results satisfy the
document tolerance. The problematic endpoint's side contact is at Z=42 mm
for R8 and Z=8 mm for the Chamfer, with measured distance below `9e-12 mm`.
The much tighter synthetic test tolerance is deliberately reported separately
from the user's authored document tolerance.

Evidence: `native-final.json`, `user-sections-final.log`, `section-tests-final.log`
and the command transcripts in the same disposable verification directory.

## Actual GUI and localization

The existing Qt GUI verifier was extended to apply the size-edit scenario to
Chamfer as well as Fillet. Four isolated runs passed on the final local build:

| Run | Duration |
| --- | ---: |
| Fillet preview | 7.087 s |
| Fillet selection/editing | 12.557 s |
| Chamfer preview | 7.132 s |
| Chamfer selection/editing | 12.815 s |

Checks include seven standard-view captures, shared authored preview wire,
endpoint labels, Cancel restoration, single-click View/Tree synchronization,
double-click dimensions, three size edits, draft without material calculation,
Undo/Redo, native readback and unchanged OK without calculation or transaction.
The final shape and Chamfer Properties screenshots were visually inspected.

The new failure message and both wrapped kernel messages are translated in
all five catalogs. The complete translation/source-coverage contract passed
in 32.61 s. Existing controls, icons, palettes and localized labels were reused;
no new visual style or control was introduced. Personal settings, the local
bending catalog (including the approved deletion of trial tools), and the
engineering index retained their pre-task hashes.

## Scope and remaining limits

This verifies individual planar curved spline rims on right extrusions and
the stated planar end modes. It does not claim arbitrary freeform supports,
every self-intersecting offset, curved terminal extensions, variable-radius
splines or every multi-edge junction. Existing applicable paths remain intact;
unsupported or invalid constructions are rejected. Linux execution is not
verified here; both platforms use the same C++ implementation and OCCT pin.

The published Windows 2026120101 ZIP and tag remain unchanged. This work updates
the local development build and is delivered as the separately requested
source commit/push.
