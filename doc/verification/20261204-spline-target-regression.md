# Spline compound target regression fixture

The December 4 Windows release preflight exposed a stale assertion in the
native spline compound test. It cyclically permuted the display triangles and
expected that to change a planar Up To target's fallback frame. Exact planar
targets now use the authored analytic surface frame, so this display-only
change correctly leaves the target unchanged. The product resolver and the
compound ownership guard did not fail.

The corrected fixture checks both contracts separately:

- Permuting triangle indices must preserve the entire resolved analytic target.
- Translating the analytic plane's parameter origin by 7 mm along its radial
  direction changes the candidate frame while preserving the same plane. The
  test independently checks the radial unit length, orthogonality, zero normal
  displacement, 7 mm in-plane displacement, unchanged normal and face identity.
  Generic final-body refresh must still leave the compound-owned cutter target
  and complete history unchanged.

Only the verifier changes. There is no product geometry, reference, placement,
persistence or localization change. The existing native suite continues to
exercise shaft and hub variants, direction exchange, repeated Up To corrections,
solid classification, native reopening and cold regeneration. The corrected
complete native suite passed in 55.78 seconds (55.85 seconds including the
CTest invocation); receipt: `build/release-0401/preflight-spline.log`.
Clean committed release gates remain required.

The broader diagnostic preflight passed 51 of 52 checks in 957.19 seconds;
this stale spline assertion was its only failure. The spline GUI passed in
18.25 seconds, including actual placement, analytical/ordered Up To, no-op
confirmation, save, repeated edits, Undo/Redo and Cancel. These are Windows
results, not Linux verification or timing comparisons.
