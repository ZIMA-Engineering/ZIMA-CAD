# Assembly motion limits and manual increments

Status: focused Windows verification passed. Signed-package acceptance is
recorded separately.

## Scope and implementation

The Assembly mate limit editor places the upper limit above the lower limit.
An absent lower limit starts at negative zero. Its Up arrow decreases the
canonical value by one millimetre or degree; Down increases it, including
crossing zero. Text entry remains signed and accepts positive lower limits.
The field tooltip explains this direction in all five application languages.
Display units and global decimal precision do not quantize authored values.

Plane-angle mates retain signed multiple-turn values and bounds. The native
orientation equation consumes the equivalent principal angle; the stored
coordinate and nearest-branch measurement retain winding. Raw component Euler
orientation fields retain their existing range: they describe a frame, rather
than a joint's accumulated turns. No native document format changes are needed.

Manual scalar controls use one-mm/one-degree increments relative to the value
at press. Small pointer samples accumulate separately from the accepted stepped
value. Numeric editing and solver APIs keep their exact values. Planar and
spatial joints and Body flexibility consume the same stepping helper. Direct
spatial point/IK manipulation remains continuous; its orientation controls step
their requested angle. Exact hard limits take precedence over the step grid.

Purple controls show bounded linear paths and angular arcs. An angular interval
of 360 degrees or more uses one circle, while its numeric label retains the
actual signed value. The ordinary dimension remains available for inspection
and Drawings, with a circle at most and the complete value. Guides are derived
display overlays, never native reference geometry. Slider endpoints use exact
reference normals and the existing constrained translation projector. Scalar
labels use the existing document-unit/precision formatter.

Angular pointer winding is independent of snapping and survives crossing the
atan2 seam. Exactly opposite successive samples remain ambiguous and are
rejected. Release preserves the camera. Existing pending-dialog ownership,
Cancel, native reference solving and Undo/Redo remain the required contracts.

## Verification matrix

| Check | Coverage | Result |
| --- | --- | --- |
| Assembly native contracts | 16 signed angles through 1080 degrees, both Flip states, exact normal equations, nearest winding, limits through 1440 degrees, native reopen and Undo/Redo; bounded guides at 0, 37 and -61 degrees | Passed, 3.640 s |
| Planar input | Existing 4,608 unquantized poses; fractional press values, accumulated small steps, multiple turns, reversal and exact Cancel; both support orders | Passed, 1.399 s |
| Spatial input | Existing 648 updates and 16 support orders; stepped scalar joints, fractional starts, exact non-grid hard stops, immediate reversal and Cancel; continuous point dragging | Passed, 0.349 s |
| Body flexibility | Linear/angular controls, pointer tilts/scales, accumulated steps, exact captured press value on Cancel, existing geometry/persistence checks | Passed, 3.306 s |
| Dimension presentation | Existing 1,344 angular cases and 648 envelopes; 140-pixel controls at three zoom scales, spans through 1440 degrees, exact arc endpoints and complete signed values; Light/Dark layout | Passed, 6.389 s |
| Unit-input dialogs | Real lower-limit Up/Down across negative zero, upper/lower ordering, multiple-turn entry, mm/cm/m/in and degree/radian display, precision and unchanged confirmation | Passed, 55.126 s |
| Translation dialogs | Actual Component Properties in cs/en/de/fr/ru, localized tooltip, negative zero, upper/lower order and unclipped 450-degree value | Passed, 19.277 s |
| Actual mouse gestures | Repeated signed Assembly drags, 1 mm/degree steps, 450/810/-810 degrees, both/one-sided limits, Flip, active references, private Properties, Cancel/Escape, Undo/Redo and reopen; partial placement with zero through three planes; revolute and spherical controls | Passed, 33.935 s |
| Camera and material work | Exact camera preservation after angular and linear release; fixed joint centers, no unnecessary body calculation or material upload in the exercised gestures | Passed within the GUI matrix |
| Localization | 6,001 keys, 5,532 calls, all five catalogs | Passed |

Logs are under `build/verification/motion-native-1209`,
`body-steps-checkpoint-1209.log`, `motion-dimension-final-1209`,
`motion-final-unit-inputs-1209`, `motion-limits-translations-1209` and
`motion-controls-final-1209`. Catalog evidence is
`pdf-and-mate-localization-1209.json`. These timings describe test execution,
not an end-to-end interactive speedup. Some checks ran alongside compilation.
Thirty-two repeated bounded-guide preparations took 21.5--25.8 ms in the small
native fixture; the drag path reuses its prepared axes and guides.

The final screenshot `Projects/test/rotation-handle.png` was inspected. The
numeric label is drawn outside the purple circle. Earlier inspection caught a
missing painter pen, followed by a label/circle collision; both were corrected,
and the GUI test now checks visible purple text pixels outside the guide.

Two new test oracles were corrected without changing production behavior:
Cancel compares against the captured floating-point press value, not a decimal
literal; display arc subdivision permits one extra segment from floating-point
rounding while independently checking exact endpoints and unchanged values.

Initial focused checks passed before the overlay/input changes: Assembly
multiple-turn equations in 3.345 seconds and unit-input controls in 41.346
seconds. Those runs are not acceptance of the later changes. The unit test
initially contained a stale Helical Sweep assertion expecting a selected circle
to survive a two-disjoint-contour base edit. Its corrected oracle follows the
existing production contract: retain the authored Sketch, clear ambiguous circle
identity, and reject it independently as a single closed contour. No Helical
Sweep production behavior changed here.

Windows testing uses Qt 6.11.0 and OCCT 8.0.1. Linux execution is not verified
on this host. The GUI matrix is finite: the new full-workspace mouse checks use
the dark theme, while shared dimension layout covers both themes. Print/PDF
output of multiple-turn angular dimensions was not separately exercised here.
Multiple bounded translation axes show the paths prepared at press; solving
still applies the complete native constraints. No Sketcher behavior or native
document format was changed. Final signed-package verification is recorded
separately.
