# Cropped detail placement preview

## Problem and change

The lightweight drawing placement renderer displayed all prepared source edges
while moving a new detail. Only the committed view used its crop. The placement
frame also enclosed the complete Part.

Placement now uses the shared crop path, including inherited crop boundaries,
both for its frame and for clipping the prepared depth image or fallback wire.
The depth image extent is intersected with the crop bounds. The source geometry,
reference identities and persisted detail definition are unchanged. Movement
continues to reuse the prepared projection and does not load or calculate a Part.

## Windows verification

- `zima_cpp_drawing_details_ui_contract`: passed in 3.98 seconds. Actual mouse
  input creates circular, elliptical and spline boundaries at scales 1.5, 3 and
  2. Each preview is moved twice before confirmation. Pixel checks require
  visible geometry inside the independently positioned crop and no new white
  geometry outside it. The selection frame matches the crop to 1e-6 pixels.
- The same test checks that the original view remains visible, movement creates
  no view or material calculation, Cancel discards the first two drafts, and OK
  commits the third. Existing checks cover later Properties, unchanged OK,
  detail-owned dimensions and guide settings, repeated dimension/label drags,
  save/reopen and Undo/Redo without modifying parent annotations.
- Neighboring drawing UI, view-control and break UI contracts passed: 13.07,
  6.02 and 2.79 seconds respectively (21.91 seconds total).
- Logs: `build/drawing-detail-parent-gate.log` and
  `build/drawing-detail-neighbor-gates.log`. Captures:
  `build/drawing-detail-placement-0.png` through `-2.png`.

Localization review: no user-visible strings changed. No document format or
shared container-placement contract changed. Linux, the final portable package,
and a forced no-OpenGL placement run have not been verified by this check.
The added pixel matrix covers newly created details with the three supported
boundary kinds; it does not claim exhaustive nested-detail or broken-parent
coverage.
