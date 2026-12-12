# Skeleton cold regeneration and offset-surface analysis

## Scope and cause

Explicit Regenerate after reopening the representative Skeleton replayed the
ordinary material history and then spent another 22 seconds completing physical
analysis. The edited-dimension scheduler was not used for this cold path. This
change reuses that scheduler for eligible simple material histories, rebuilding
the unsupported prefix with the current kernel first. Saved boundaries provide
reference ancestry only; their geometry cannot satisfy the cold calculation.
Sheet histories, unsupported consumers and other existing exclusions retain the
ordinary evaluator. The shared placement solver and native format are unchanged.

The physical-analysis bottleneck was integration of rectangular offset surfaces
whose basis is a BSpline. OCCT's offset adaptor does not expose the underlying
knot spans. Boolean trimming also represented some exact straight UV boundaries
as BSplines, which the previous rectangular-domain detector did not recognize.

## Exact surface integration

The analysis helper now certifies a straight spline trim from its entire trimmed
control polygon: positive weights, collinearity and ordered poles within the
endpoint segment. Curved, backtracking and otherwise unsupported trims fall back
to the existing integration path. This is not a sampled-polyline approximation.

Certified offset domains are partitioned at both basis U and V knots. Each
temporary patch evaluates the actual offset surface, including its orientation.
No analysis patch enters model geometry, persisted topology or reference identity.
For these patches, a paired 16/32-point Gauss rule integrates all ten volume,
first-moment and second-moment quantities together using exact surface positions
and derivatives. For a homogeneous monomial m of degree d, the flux integrand is
`m * r.dot(du.cross(dv)) / (d + 3)`. Compensated summation, deterministic subdivision
and a per-moment 1e-12 error budget are used, with an explicit floating-point
roundoff allowance. Depth/evaluation exhaustion falls back to full OCCT GK
integration of volume, centroid and inertia at 1e-12. Unsupported faces retain
their established evaluators. Final contributions are summed in stable order.

An initial V-only partition and ordinary Gauss tensor calculation were rejected:
independent offset-cylinder inertia checks detected an error. Explicit U breaks
and the full ten-moment calculation are required. The accepted implementation
does not lower numerical precision to obtain its timing.

Source-topology correspondence additionally skips incidence reconstruction when
every eligible previous alias already exists in the current packet. This retains
the existing rule that a current alias and its bounded domain are authoritative.

## Windows measurements

Input: `skeleton-clean-candidate-1212.prtz`, SHA-256
`72f47ff38432ff2b33dcad08920eeafd7b6217fa3394fbf807a52e3f6c19c575`.
Measurements used isolated copies and no concurrent build or timing workload.

| Native cold Regenerate phase | Ordinary baseline | New path |
| --- | ---: | ---: |
| Geometry | 42.085 s | 24.482 s |
| External references | 0.650 s | 0.605 s |
| Result physical analysis | 21.913 s | 2.614 s |
| Complete native operation | 65.078 s | 28.291 s |
| Calculated history operations | 30 | 22 |

Batching without the analysis improvement took 48.107 s. The actual offset/span
integration portion of final analysis now took 1.882 s; 28.291 s is the complete
native regeneration, not GUI latency. The original source was never overwritten.

The separate first 25-to-20 mm edit took 17.791 s with the default 24 OCCT threads
and 17.074 s with four threads. This modest difference does not justify changing
global scheduling. Actual GUI dimension confirmation took **18.428 s**, with
15 calculated history operations. These results do **not** establish an editing
speedup against the earlier 15.4-second GUI measurement or achieve the requested
single-digit target. Material batching, retained Cut checkpoints and presentation
remain substantial costs. Cold regeneration and editing must not be conflated.

## Verification

- Seven native CTest suites passed: history reference views, direct-batch edge
  treatments, owned reference refresh, edited placement input, CNC herringbone
  kernel/short cases and spline-span properties (242.11 seconds total).
- The new cold-regeneration regression covers successive depths 25/20/28,
  required intermediate Cut volumes, complete physical analysis, native reopen,
  authored-definition equality and unchanged repeated regeneration with zero
  history operations and no Undo transaction.
- Independent exact-cylinder offset boundaries at -2/0/+2 verify volume,
  centroid and every inertia component to 1e-9 relative tolerance, including
  rotation/translation. Serial and parallel results are identical; source BRep
  serialization is unchanged. These analytic fixtures use boundary compounds;
  real modeled solids are covered separately by the native gear and Skeleton
  checks. They do not claim exhaustive arbitrary-surface coverage.
- Plane and cylinder face contributions match the established OCCT convention
  for both orientations and two moment origins, checking compatibility of the
  new flux integrator with unchanged face evaluators.
- The real GUI dimension test passed confirmation, Undo/Redo and native
  save/reopen on a private Windows desktop. Its total harness duration includes
  startup and persistence and is not the dimension latency.
- Exact solid subtraction in both directions found zero missing/excess material
  for cold regeneration and the first dimension edit against the ordinary
  evaluator from the same input. BRep validity passed. Authored definitions
  match; only the disposable calculation-definition fingerprint differs.
- The repeated 20/25/20 sequence also matches the ordinary evaluator with zero
  missing/excess material and unchanged authored definitions apart from that
  fingerprint. Both paths passed Undo/Redo and native reopen. These additional
  checks ran concurrently with storage maintenance and are correctness evidence,
  not representative timing measurements. Comparing the first edit against an
  older third-edit control initially failed: the histories had different edit
  sequences. The repeated-path comparison verifies the appropriate control;
  this does not establish that the existing Sketch solver is path-independent.
  Follow-up independent equations identify a free opening angle in downstream
  Sketch `01a1719e094e77f5bee199d5ef4c4a4a`: both 50 mm legs, symmetry and
  attachment equations remain satisfied (residual below 1.3e-12), while the
  half-angle changes from 36.5318557 to 36.1781425 degrees across those different
  edit sequences. A continuous perturbed-angle construction also satisfies the
  authored constraints. Both evaluators produce the same result for a matched
  sequence. No constraint was added to the user's model. Evidence is in
  `edit-sequence-differences.json` and `edit-sequence-equations.json` beside the
  other verification records.
- No user-visible strings changed. All five catalogs and formatting placeholders
  pass: 6,136 merged keys, 5,664 production translation calls, no missing entries.
- Native Linux execution remains unverified. Shared C++ is used on both systems.

Evidence: `build/verification/history-cursor-format-1212/` contains the baseline,
batched and final regeneration profiles, native test log, integration experiments,
dimension profiles and localization report. GUI evidence is under
`build/verification/skeleton-final-dimension-1212/`. Accepted GUI candidate SHA-256:
`2950296307546463c6860e49babeeafc97d9592f6fa897790c9a4410aec9b25f`.
