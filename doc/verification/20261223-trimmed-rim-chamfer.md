# Chamfer on a trimmed circular edge

Verified on Windows in the C++ Release build. The ZIMA calculation accepts a
single open circular edge with coaxial cylindrical or conical supports or a
perpendicular plane. Its section rotates through the trimmed parameter span.
The two vertices retain their end definitions. Full circles keep their periodic
path. This change does not modify the OCCT method or the native file format.

## Reproduction without project files

Extrude a half disk of radius 20 mm by 30 mm. Apply an equal-distance 1 mm
OCCT chamfer on the upper arc. On the new cylinder/cone junction apply a 2 mm
ZIMA chamfer. The nominal section extends beyond the narrow bevel. The new
surface ends at the original top plane. Its preview uses the same intersection
and retains the nominal 2 mm dimension.

- `zima_cpp_occt_planar_edge_chamfer_tests` checks analytic volumes for 180,
  270 and 360 degree sweeps, both A/B support choices and a second bevel on the
  semicircle in either edge orientation. It checks the resulting conical face.
- `zima_cpp_edge_treatment_command_tests` checks the preview against the native
  boundary, both terminals, the dimension and zero body calculations during
  preview. It repeats these checks after Undo/Redo and native save/reopen.

## Isolated Part check

The reported semicircle has an internal radius of 105 mm and a preceding
1 mm bevel. With radial distance measured outwards from the cylinder and height
from the selected edge, the cutter triangle has corners (0, 0), (0, −2) and
(√2, √2) in millimetres. Clip at height 1 mm. The cut intersects that plane
at radial distance 3√2 / (2 + √2) mm. Integrating π times the distance to the
axis over the clipped section predicts 451.82800075 mm³ of removed material.
The calculated difference was 451.82800079 mm³.

Regeneration of a copy with the original 2 mm definition, Undo/Redo, save
and reopen succeeded. In separate trials the largest distance from any wire
sample to the exact result edges stayed below 1e-10 mm before and after
reopening for 2 × 2 mm, 2 × 3 mm and 2 mm at 30 degrees, including both
side choices for the asymmetric cases. The R2 fillet succeeded in both
methods. The separate OCCT chamfer method still failed on this 2 × 2 mm case.
