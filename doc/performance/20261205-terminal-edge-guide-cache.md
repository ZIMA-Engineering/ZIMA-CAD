# Terminal edge-guide cache on the Toyota cut

## Scope and cause

This continues the personal Windows checkpoint `2026120501`. That installed
checkpoint remains separate from the following candidate changes. The example
uses private native copies of the 175,494,212-byte Toyota G92K1 STEP and the
actual GUI-authored subtractive Feature. No user source model is changed.

The per-history edge-guide cache serializes the exact trimmed face and edge to
prove reuse. Its lifetime ends with the explicit evaluation. On this incremental
cut, the final packet generated 1,094 cache misses, zero hits and approximately
64 MiB of retained signatures/results. Signature creation alone took 6.99 s.
There was no subsequent packet to use those entries.

The candidate leaves source and intermediate packets unchanged. At the final
published history boundary, it bypasses an empty guide cache. An already populated
cache remains available. The same exact guide calculation, tolerances, trimmed
supports and current reference publication are used. No tessellation, geometric
equation, native format or placement contract is changed.

## Read-only comparison

`zima_cpp_step_model_contract_tests --native-incremental-performance INPUT EDITED`
loads the persisted input prefix and the edited native definition, then measures
ordinary deferred-analysis incremental evaluation. Full serialized BodyResult
SHA-256 checks run outside that interval. Both files are read-only.

Windows Release, OCCT 8.0.1, the existing warmed private fixtures:

| Policy | Incremental evaluation | Signature preparation | Final edge packet |
| --- | ---: | ---: | ---: |
| Previous cache policy | 34.372 s | 6.994 s | 17.599 s |
| Diagnostic: disable all guide reuse | 26.708 s | effectively zero | 9.994 s |
| Candidate: bypass empty terminal cache | 27.679 s | effectively zero | 10.307 s |
| Same candidate binary, force previous policy | 37.955 s | 7.861 s | see retained-policy log |

These are individual runs, not a statistical benchmark or an end-to-end GUI
speedup claim. Loading, digest construction and destruction are outside the
calculation interval. Digest construction is intentionally expensive; its peak
memory is not a measurement of interactive cut memory.

The baseline and fully disabled diagnostic matched both complete boundary hashes:

- Input: `5e9c60bf59d4fdd91bc5674a7b3cb8b4a3b133644de85b1b2f5411356b33aa9f`;
  205,818 vertices and 284,803 triangles.
- Cut: `3eec181fe29d2f41840a82b19195b05579af3f2026fa888077838dc86291f529`;
  205,489 vertices and 284,117 triangles.

The final two runs used the same candidate binary and matched both complete
boundary hashes. The input hash remains the one above; the cut hash is
`6bfaebb4ce98c008a9a06801d06ebc9f9e8144926a09a4b718dc0648062045cc`.
The complete serialization includes the kernel producer's code hash in the
incremental-history metadata. Comparing different builds therefore changes that
metadata. No fields were excluded from the within-build equivalence comparison.

Evidence is under `build/verification/toyota-step-20261205/`, particularly
`incremental-guide-baseline.log`, `incremental-guide-disabled.log`,
`incremental-guide-terminal-policy.log` and
`incremental-guide-retained-fields.log`. Dependent gates and GUI measurement
remain pending at this writing.

## First-Save investigation

The separate read-only `--native-face-delta-profile INPUT EDITED` probe compares
full exact oriented face archives, including multiplicity, without triangulations.
It integrates only unmatched oriented faces using the same 1e-12 GK tolerance
and a common reference point, then reports its volume estimate against the
previous independently completed full analysis. This is a feasibility probe,
not an accepted replacement for physical analysis. Centroid, inertia, area,
accumulated error, topology changes and the complete lifecycle require independent
verification before any production change. No such change has been made.

This archive-matching approach is rejected for interactive use. Matching alone
took 47.350 s and proved only 2,877 byte-identical faces out of 6,344 input and
6,348 output faces. Archive differences can include harmless topology flags or
tolerances; the unmatched count is not a count of changed mathematical surfaces.
The serial integration diagnostic was stopped after more than nine minutes
without a final result. No volume-equivalence claim follows from this probe.

## Limits

The previous GUI cut took 38.540 s and its first Save 757.357 s. Neither is
replaced by the kernel-only numbers above. The target of a few seconds remains
unmet. Linux verification is outstanding. There are no new user-visible strings;
new text is diagnostic-only, so existing five-language catalogs are unchanged.
