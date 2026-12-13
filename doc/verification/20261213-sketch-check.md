# Sketch check verification on Windows

The command evaluates the current Sketch on a copy. Failed new dimensions and
explicit relations are retried with removable equations omitted to locate a
blocking set. That set can change when a row is removed. It is not a list of
every mathematically possible repair. The final draft uses the normal edit,
validation and solver. The original remains in the document until OK.

## Results

- The Windows Release build passed 17 existing Sketch tests covering
  serialization, the Sketcher contract, symmetric junctions, dragging, mechanisms,
  engineering profiles, trim fragments and contacts, angle sectors, external
  midpoints, keypoint contacts, coordinate frames, horizontal and vertical view
  mapping, dimension and relation commands, rounded mirrors and mirrored tangency.
- The new native check test passed for both endpoint orders on an externally
  anchored horizontal segment. With a locked length, three drags preserved the
  serialized state. With an unlocked length, each drag updated its value and
  stayed horizontal. Three length changes preserved the anchor, direction and
  read-only external reference. The test also covers replacing radius with
  diameter and vice versa, three successive changes per case, two fixed points
  and an invalid target that must not offer a repair.
- The check UI test ran 16 additional native cases per invocation. Both signs,
  both endpoint orders, locked and unlocked drivers and horizontal and vertical
  constraints were crossed. It checked the remaining degrees of freedom,
  exclusion of an unrelated dimension, repeated point moves, length edits,
  replacement identity, restoration and serialization. This portion took
  26 to 44 ms per 16 cases across six Windows runs.
- The GUI test passed with Czech, English, German, French, Polish and Russian
  settings. It sent mouse events to the view and table, inspected a dimension
  in both directions, placed a duplicate dimension, removed the previous
  driver and undid that change. It exercised an automatically blocked
  horizontal relation, removal, restoration, conversion to reference,
  cancellation, confirmation, constraint selection and deletion, Undo/Redo
  and saving and reopening a Part. The toolbar, Sketch exit and geometry
  role UI checks also passed. The exit check exercised 12 combinations of
  plane, radius or diameter and fixation.
- The translation contract passed for all six catalogs.

## Limits

The new GUI scenario uses a Part and a straight segment. Additional existing
tests cover curved geometry, trimming and external sources separately. The
new dialog was not exercised end to end for every curve pair, tangency branch,
embedded profile, Assembly, concurrent edit or dimension type. No Linux build
or large-sketch latency measurement was performed. The checks do not change
the document format.
