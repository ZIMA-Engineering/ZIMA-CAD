# Sketcher origin during an uncommitted placement

The Body Sketch GUI test failed on the previous build. A temporary trace
counted three axes belonging to the container and three to the Body in the
same displayed mesh. The Body Origin was not explicitly visible. The preview
used a new reference but Sketcher read the old unplaced container from history.

The ordinary Sketch preview now retains its resolved placement on the
existing transient Tree editor container. Sketcher displays that Origin,
transformed by the owning Body once. Automatic Body axes remain available
when the Sketch has no placement references. This changes presentation only.
The shared placement solver and native file formats are unchanged.

## Windows Release verification

- The Body Sketch UI check opens the unplaced Sketch, returns to Properties,
  adds a Body Origin reference and enters Sketcher again. It checks all three
  container axes at (80, 40, 25), no automatic Body axes, the transformed point
  at (80, 40, 5), and the offset preview at 3.25 mm followed by 0 mm.
- The previous test tried to read edits from disk during Sketcher and expected
  Cancel to persist them. The updated check inspects the active draft, verifies
  isolation before OK and reads the saved file after Finish and OK. It checks
  both common tangents, a point entered by mouse, a projected point from an
  earlier Body and the dependency after regeneration.
- Rotated dimension grips and shared perpendicular junction mouse dragging
  passed, including the perpendicular equation, native reload and Undo/Redo.
  The origin picking and return tests passed for Sketch, Flat, Holes and Bend.
  External reference checks passed including line segments and direction order.
- The keypoint GUI test intermittently lost its synthetic hover on both builds
  with desktop windows. The offscreen run passed. The Windows test now honors
  the hidden-window verification flag. All four conic types passed with both
  selection orders, independent contact deletion, three drags, Undo/Redo
  and native reopen.
- All 16 selected native suites passed. They covered Sketcher contracts,
  serialization, angle sectors, symmetric and perpendicular junctions,
  contour and mirror dragging, external midpoints, fragments and contact
  trimming, trimmed rectangles, equal circle dimensions, rounded wings,
  native tangency, double circle tangency and keypoint contacts.
- No new UI strings. The translation contract passed. Linux, an explicitly
  pinned Body Origin during an edit and the full Cartesian product of dimension
  kinds, locking, driving and constraint states in this rotated GUI fixture
  were not tested. No dimension or constraint algorithm changed.
