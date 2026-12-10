# Stable local Bend path anchor

## Release blocker and cause

The clean Windows release build at `606cb16825038b3af0e3430a625f56170c9893a8`
passed 16 of 17 mandatory Sheet tests. The boundary-skeleton matrix failed on
the drafted box when its first Bend start correction returned to zero: the
materialized preparation needed one material evaluation, while boundary-first
preparation needed two. Packaging stopped before creating an archive.

The focused diagnostic reproduced the failure. Reference resolution changed a
start-point X coordinate from zero to `-2.719262146893782e-32`. Projecting a
translated world-space endpoint and subtracting that projection changed the
embedded Bend path origin's Z coordinate to `-7.388253055017716e-33`. This changed
the history definition and caused an additional settling/material pass.

## Change

Compute the line's perpendicular offset in the authored Sketch plane. For local
endpoints A and B, let d = B - A and n = (-d.y, d.x) / |d|. The closest point on
the infinite authored line to the Sketch origin is n times dot(A, n). Transform
that point with the existing Sketch frame. An axis-aligned line through the
Sketch origin therefore retains that exact origin when its endpoints move along
the line, including corrections near zero.

Only the Bend path anchor calculation changes. The implementation does not round
coordinates, relax a tolerance, change reference identity, change the shared
placement solver or introduce a native format change. The existing other frame
quantities and feature ownership remain on their established paths.

## Verification

- `bend-frame-anchor-v1.log`: 720 cases passed, covering three origin magnitudes
  through 1e8 mm, four plane orientations, three line slopes, zero/nonzero offsets,
  both endpoint orders and five successive corrections. Checks cover an
  independent line-projection equation, exact origin equality for a zero-offset
  horizontal profile, unchanged authored input, idempotent preparation and native
  Sketch roundtrip. These are frame checks, not 720 mouse-drag tests.
- `bend-local-anchor-drafted-v1.log`: the previously failing drafted-box matrix
  passed its original operation-count comparison. Both preparation paths passed
  native save/reopen, cold regeneration, exact bidirectional solid differences,
  trimmed boundary probes at 1e-7 mm, non-overlap, developed material and the
  independent Bend allowance equations. This focused invocation tested one box;
  its initial diagnostic executable still printed the older six-box completion
  label. The final test runner now reports the actual count and rejects unknown
  fixture names. The default mandatory invocation still runs all six boxes.
- `bend-local-anchor-side-v1.json`: the existing attachment suite passed in
  7.350 s, accepting 36 cases and rejecting none. It covers repeated angle changes,
  analytic annular-sector volume, native reopen/cold calculation, reference
  identity, Undo/Redo and the existing failed-confirmation lifecycle. The 720
  frame cases also run at the start of this suite.

- The clean Windows build at `c379e17f9bae330e1c6c3a4f9efa9d7cb00c81b9`
  passed all 17 mandatory Sheet gates in 1426.79 s. The complete six-box
  boundary-skeleton and source-edit gate passed in 1194.91 s, including source
  radius/length/placement edits, RIP sector loss and repair, exact trimmed
  boundaries, persistence, cold calculation, Undo/Redo and sheet states. The
  staged receipt is `C:/zcb/releases/0701/r/sheet-branch-tests.log`.

The diagnostic logs are under `build/verification/`. This verifies the Bend fix;
the release remains blocked by a separate stepped-spline runout reference-identity
failure found by the following native gate. No candidate archive was produced.
All release acceptance must pass before publication. Native Linux execution
remains unverified. Localization review: the change adds no application-visible
text or translation keys.
